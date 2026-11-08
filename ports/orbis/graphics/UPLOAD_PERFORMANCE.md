# Draw upload and bounded tracing costs

The user requested performance work before further control tests.

Draws previously allocated a temporary packed vertex/index payload, then copied
it into immutable mapped upload storage and freed the temporary. The Vulkan
path now reserves that same upload storage and packs directly into it. Payload
limits, alignment, snapshot retirement, upload continuation and index semantics
remain shared with the copying path. Source validation precedes reservation;
invalid source ranges must not consume upload storage. Uniform uploads retain
the copying entry point. Contexts without the optional mapping callback keep the
previous path (also used as the probe's negative/performance control).

The GL diagnostic logger previously formatted and acquired its spin lock even
after reaching TRACE_LIMIT. A separate atomic saturation flag now skips those
calls. The explicit trace-reset marker clears it under the existing lock.
This optimizes diagnostic runs; it does not claim to accelerate logging-disabled
builds. It also prevents the discarded-line counter from wrapping.

## Verification

The standalone Orbis client has no MCP endpoint. Existing run-emulator.py and
control-client.py provide bounded execution and captures; Linux MCP was not
needed for these adapter changes. All proprietary inputs, captures and sessions
remain local and ignored.

Native integer_vertex_probe alternates copy/direct upload six times in one
process, records 512 draws per round, and checks red/green GPU pixels from
separate snapshots before retiring them. The complete existing probe also
checks indexed/instanced inputs, conversions, bounds, and the real 288 MiB
upload rollover. Small recording-time samples are noisy and are not FPS.

Initial direct-upload build: run-urhkohhy completed, guest_pass=true,
cleanup_complete=true, Vulkan validation enabled. Copy recording times were
1.902/3.345/0.582 ms; direct 0.521/3.096/3.414 ms. These do NOT establish a speedup.
86/86 host tests passed, including after extracting source prevalidation.
Final native run-4_a4iucx also completed with guest_pass/cleanup true and
Vulkan validation. Its copy times were 4.108/2.113/0.205 ms; direct
2.519/2.275/2.099 ms. Again, no reliable speedup in this small benchmark.

Real-client direct-upload run-egvp3nfd reached the authenticated home screen and
Steal a Wild Horse's 3D scene, with an avatar visible. World signs/posters remain
striped. No movement tests were performed. The full 420-second observation completed normally: exit 0, cleanup true,
736 presentations, 23895 polls and no RBXCRASH marker. This run predates the source
prevalidation refactor and saturated-log fast path. Its private 10-second perf
capture contains 2229 samples; the running ELF was relinked during the run, so
symbol attribution against the new build must not be used. Preserve the raw
capture for exact-image analysis rather than guessing an allocation owner.

End-to-end playability/performance improvement and physical PS4 behavior are
not established. Removing known allocation/copy work is not sufficient evidence
of a useful frame-rate gain. Guest allocation bookkeeping still allocates native
unordered_set nodes; quantify that separately before replacing its ownership
semantics or attributing the remaining allocator samples to it.

Final client run-5f0d7iml reaches the same game's 3D scene. Private matched-ELF
profile: build/direct-pack-final-profile.elf and direct-pack-final-perf.data.
A 10-second/99 Hz user-cycle sample contains 2211 samples, 1009 in the owned
native ELF. Leading owned functions: memset 212 (9.59% of all samples), malloc
163 (7.37%), __bin_chunk 160 (7.24%), pack_validated_instances 105 (4.75%),
memcpy 66 (2.99%), registry Guard 60 (2.71%), thin packing 18 (0.81%).
This is another server/scene and is NOT a matched before/after FPS benchmark.
Allocation owners cannot be inferred from these leaf samples. In particular,
unchanged low presentation progress means no user-visible speedup is claimed.

Saturated-log/rearm check in final client: the first capped file stayed at
9693814 bytes across later observations; the reset marker was consumed,
TRACE_REARM appeared once, and the log capped again with two TRACE_LIMIT
markers in total. The second capped file size was 19340910 bytes.

Final run-5f0d7iml completed the full 300-second observation: emulator exit 0,
cleanup_complete=true, activity_observation_completed=true, 482 presentations,
17080 polls, no RBXCRASH marker and no VUID/Validation Error in emulator.log.
Presentation totals include startup/UI and must not be reported as gameplay FPS.
Both temporary emulator sessions have ended. No physical PS4 was tested.

## Inclusive phase timing and bounded uniform clearing (2026-10-31)

`--client-frame-profile` is opt-in for the standalone Activity probe. It writes
`cordial-frame-times.log` every 30 presentations, capped at 4096 records. Phases
are inclusive monotonic wall times, not CPU samples: GL contains draw, draw
contains pack/uniforms, and present contains submit/wait/retirement. Do not sum
nested phases or turn presentation totals into gameplay FPS. Texture-internal
fence waits are inside uniforms, not the frame-submit wait counter. Captures add
readback work; avoid those intervals. Reset starts a new measurement interval.
No engine hooks, auth contents or proprietary inputs are added to the trace.

Baseline run-ppqkg0lf reached Steal a Wild Horse's 3D scene (fresh capture and
Welcome Back dialog). Before a later overlapping test, game rows 210/240 took
15.17/15.19 seconds per 30 presentations: uniforms 6.56/6.70 s, packing
1.83/1.84 s, full GL 11.33/11.31 s, present 3.60/3.62 s. This is diagnostic
localization, not an input-driven FPS benchmark. The earlier run-gg5z68yn
remained in menus and must not be cited as gameplay performance.

Uniform packing cleared its entire 256 KiB stack capacity on every actual
draw. It now checks capacity and clears only `uniform_bytes`, the uploaded
prefix, preserving alignment padding and the defined zero tail for short UBO
bindings. Unused stack capacity is neither read nor uploaded. Existing native
pixel tests cover 14 simultaneous named blocks, a short range with a canary
outside it, large arrays, sampler-only programs and snapshot isolation.

The timing fixture checks exact draw/pack/present counts, positive fence elapsed
time and unchanged counters with profiling disabled. A prematurely launched
run-ofs6_zp0 briefly overlapped the baseline client and was deliberately stopped;
it is not an accepted timing/complete-test result. Repeat GPU tests sequentially.
Host tests pass 86/86. No end-to-end speedup or physical PS4 result is claimed.

Final sequential native run-4jhhexu8: guest_pass=true, cleanup_complete=true;
runner terminates after PASS (exit -15). All pixel fixtures and new timing
assertions pass, with no VUID/validation-error matches. Final host86/86 passes.
Baseline run-ppqkg0lf completed its 600-second observation, exit 0, cleanup true.

Candidate run-lhoqc9up reached the authenticated home/details/3D scene; fresh
capture build/uniform-prefix-game.png shows avatar/world and existing striped
world textures. No movement was driven. Steady windows 90/120/150 take
26.63/25.29/20.22 s per 30 presentations, with uniforms15.53/14.53/11.53 s.
This is NOT a measured speedup: unlike baseline's30 submits/window, this scene
has77/76/58 and a different live server/world state. Clear-size reduction is a
code-work reduction only; end-to-end acceptance still needs matched active
workloads/repeats. Further localization should split descriptor allocation,
texture lookup/upload and texture-internal fence waits inside uniforms.

Candidate240-second observation completed normally: exit 0, cleanup true,
activity_observation_completed=true; no RBXCRASH/VUID/Validation Error matches.
No temporary emulator remains from these runs.

## Reuse synchronous texture transition recording storage (2026-10-31)

The phase trace now separates texture lookup, complete texture snapshot work,
texture fence waits (including mips/volume/cube), descriptor pool/set allocation
and uniform upload copying. These remain inclusive wall times, not additive CPU
samples. Existing native runner/control is used because standalone Orbis has no
MCP endpoint. Private sessions/assets remain ignored and local.

Instrumented baseline run-baddkq10 completed240s, exit 0/cleanup true. It reached
Steal a Wild Horse's3D scene. Game windows60/90: texture work13.60/13.83s,
lookup0.183/0.170s, texture fence wait0.146/0.151s, descriptor allocation
1.50/1.39s, uniform upload0.033/0.032s. Those windows include1320/1364 texture
transitions. The main cost was thus texture creation, not lookup or fence wait.
Native driver source confirms every new command buffer allocates16MiB of PM4
recording storage. Both linear and tiled upload paths created and destroyed
such storage for each texture transition.

Both paths now share one lazily created pool/command/fence per PS4GL context.
Each upload retains its synchronous fence wait. Only completed recording storage
is reset/reused; no barriers, texture revisions or immutable snapshots are
skipped. Partial setup/recording failures clean up the pool/fence; failed waits
retain the previous device-idle retirement rule. Full shader/device teardown
releases retained storage before clearing the device. This retains one16MiB
recording buffer plus driver metadata between uploads; it is not a texture
cache-budget increase and does not retain texture payloads.

Host86/86 passes. Native run-ql88e65n passes the complete pixel suite with
validation enabled, including mutation/deletion/snapshot/mip/volume/cube tests;
added assertions check that upload recording handles survive the storage tests
and frame retirement. No validation-error matches. Physical PS4 is untested.

Candidate run-0p0qaeq9 reaches3D. Window60:13261 draws,1271 texture waits,
texture work2.124s, descriptors1.549s, total window19.527s; baseline window60:
13302 draws,1320 waits, texture work13.603s, descriptors1.501s, window31.011s.
This supports the localized allocation hypothesis; it is not a matched
input-driven FPS benchmark (different live world/server, captures in window60).
Existing striped textures remain. Next costs include vertex packing, descriptor
allocation and frame retirement; retain safe GPU lifetime boundaries.

Candidate completed 240 seconds with exit 0, cleanup true and no
RBXCRASH/VUID/Validation Error matches. Later capture-free windows150/180:
texture2.009/1.878s, packing3.851/3.754s, descriptor allocation1.461/1.408s,
retirement2.659/2.593s. Reduced texture cost persists within this run. This is
not yet a matched repeat/control performance acceptance or physical PS4 test.
Late capture shows world animation changed, but no local avatar is visible;
whether that is camera/server state or a rendering defect is unresolved. Do not
claim complete visual correctness from this run. Existing striped signs remain.

## Same-session texture control and per-draw vertex layout (2026-10-31)

With `--client-frame-profile` only, presence of the private data marker
`cordial-texture-upload-transient` disables retention after each completed upload.
Remove it to restore reuse. The marker is checked after present; switching emits
TEXTURE_UPLOAD_MODE and discards a partial timing window. It changes only owned
adapter allocation lifetime, not engine state, and is off by default. The native
storage pixel suite is run in both modes, covering mutations/mips/deletion and
snapshot isolation; the transient mode must leave no retained upload handles.
Host86/86 and native run-adkx2zj0 pass (before the vertex-layout change).

run-biwnfgo6 compares reuse/transient/reuse in one live server without moving the
camera or driving gameplay. Capture-free windows: reuse210/240 texture work
1.293/1.291s for605/665 uploads; transient273/303 texture7.052/6.165s for643/540
uploads; restored reuse398 texture1.136s for508 uploads. Other players/world
state still vary, so this is repeatable phase-local evidence, not gameplay FPS.
Fresh captures show the local avatar in all three modes. The missing avatar in
the previous run is not a deterministic consequence of command reuse; its actual
cause remains unknown. Existing striped world signs remain in both modes.

Vertex packing now builds a compact list of active source layouts once per draw.
Source stride/base, input kind, component width and normalization denominator
are no longer decoded inside each vertex/component iteration. Row/attribute
order, integer conversion, division/clamping, default components, instance
selection and validation-before-write remain unchanged. No persistent state is
cached, so buffer/VAO/program changes are picked up on each draw. Performance of
this separate change is not established by the earlier texture A/B/A run.

The 420-second A/B/A observation completed with exit 0/cleanup true and no
RBXCRASH/VUID/Validation Error matches. Final vertex-layout host86/86 and native
run-tigv2ab1 pass, including typed/default/gapped inputs, normalization,
instancing, invalid-range guards and both texture upload lifetimes. Candidate
run-3hxi_cnh reaches the 3D world with the local avatar visible. Capture-free
window150 records packing0.840s for7167 draws, but this scene differs from the
A/B/A scene: no isolated vertex speedup is claimed. The shader/texture corruption
on world signs persists; this is not general rendering or physical-PS4 proof.

Final candidate completed its240-second observation and Activity teardown plus
all guest finalizers. Runner cleanup then sent SIGTERM (emulator exit-15,
cleanup_forced=false, cleanup_complete=true); do not describe this as exit 0.
No RBXCRASH/VUID/Validation Error matches. All owned emulator sessions ended.

## Descriptor retirement and bounded reuse (2026-10-31)

Optional timing now separates cache maintenance, descriptor destruction,
texture retirement, snapshot records, upload pages and target collection.
Descriptor retirement call counts include vertex-only snapshot records; they
are not a count of actual Vulkan descriptor pools. Inclusive timings remain
non-additive. Standalone Orbis has no MCP; existing runner/control is used.

Instrumented baseline run-hf9k7w4f completed 240 seconds, exit 0/cleanup true.
Post-join window180: total retirement1.345s, descriptor retirement0.905s,
textures0.296s, upload pages0.129s. This selects descriptor lifetime, not vertex
page retention, as the next target. Native driver allocation gives each set its
own GNM resource table, released when its per-draw pool is destroyed.

A context cache now retains at most128 completed pool/set/layout triples.
Only an identical descriptor layout is eligible; removing a cache entry gives
exclusive ownership to the new snapshot. Every shader-visible binding is
rewritten. In-flight snapshots never enter this cache; retirement is still after
GPU completion. Overflow and failed uploads destroy their pools. Full device
teardown drains the cache before discarding the device. This retains bounded
descriptor resources, not upload pages or texture payload ownership. Donor
Vulkan code and all existing upload/texture budgets remain unchanged.

With --client-frame-profile, the private data marker
cordial-descriptor-cache-disabled provides a lifetime control. Switching resets
partial timing windows. The default is reuse. Disabled retirement drains all
cached pools; exact-layout mismatches allocate normally rather than borrowing
another program's bindings.

Host86/86 and native run-_yi0osn1 pass. The initial run-iiqvv8y3 test had no
uniforms/samplers and therefore allocated no descriptors; its new cache-entry
assertion correctly failed. The fixture now uses a real uniform. It alternates
cache on/off/on for six512-draw rounds, checks the128-entry bound, no reuse or
retained entries when disabled, and reuse when reenabled. A further test
strengthening changes gain per draw and per frame to detect stale uniform
bindings; its shader also scales alpha, which must be reflected in expectations.

Candidate run-v3n2drnx completed300 seconds, exit 0/cleanup true, guest finalizers
complete and no crash/validation-error matches. A fresh capture shows world and
local avatar with existing striped signs. Window240 reports descriptor allocation
0.650s and retirement0.774s for8810 draws. This differs from the baseline scene;
it does not prove a gameplay speedup. The attempted live disable marker arrived
at the end of the observation, so there is no accepted same-session client A/B
comparison. Native pixel/control evidence is separate from that missing metric.

Final strengthened run-nbf2i1hx passes the complete pixel suite, guest_pass and
cleanup true, with no validation-error matches (runner stops after PASS, exit-15).
Across on/off/on rounds the left RGBA alternates191,0,0,191 and64,0,0,64; the
right remains0,255,0,255. The earlier strengthened run-93tpddzq expected alpha255
while multiplying all RGBA channels by gain; that stale fixture expectation was
corrected, not the renderer. Pixel values now verify both uniform updates and
snapshot isolation. Production code is identical to the real-client candidate;
only the fixture was strengthened afterwards. No temporary emulator remains.

## Descriptor cache same-session A/B/A result (2026-10-31)

run-h5z7twc4 uses unchanged production commit a86e305. Existing native runner
and control-client navigate to Steal a Wild Horse. An ignored local observer
only reads the existing timing log and toggles the existing owned-adapter marker
(no engine hooks; standalone Orbis has no MCP). Four complete30-frame windows
per phase, one discarded warm-up window initially and after each acknowledged
mode change; windows containing readbacks are rejected. No builds, other GPU
tests or gameplay input are driven during the measured interval. The session
and server remain the same; other players/world state can still change.

Times below are weighted sums divided by descriptor_alloc_calls (one uniform
snapshot per measured draw), not by retirement calls, which also count vertex
snapshots. Combined cost means descriptor allocation plus descriptor retirement;
these two phases do not overlap.

| Mode | End-frame windows | Draws | Allocation us/draw | Retirement us/draw | Combined us/draw |
|---|---|---:|---:|---:|---:|
| On | 180,210,240,270 | 38302 | 84.84 | 109.89 | 194.72 |
| Off | 331,361,391,421 | 38611 | 111.83 | 148.61 | 260.43 |
| On again | 482,512,542,572 | 39540 | 78.32 | 98.94 | 177.25 |

Individual combined costs: on198.48/190.99/192.77/196.57; off262.12/269.07/
248.08/262.39; on179.94/175.20/178.36/175.53us per draw. The ranges do not
intersect. Relative to off, the enabled phases reduce this measured cost by
25.2% and31.9%. This supports keeping the bounded cache.

This is NOT a25-32% gameplay FPS claim. Mean30-frame wall windows were
10.957/11.843/11.824s, and vertex packing1.589/1.553/1.691s respectively;
the final enabled phase did not restore the first total-window duration.
No input-driven FPS benchmark was performed. Post-measurement capture shows
world/avatar still rendered; existing striped signs persist. Private raw numeric
results are build/descriptor-aba-results.json; all12 accepted windows have zero
readback calls. The observer completed all three phases and restored cache on.

Full600-second observation completed: exit 0, cleanup complete, guest finalizers
complete, no RBXCRASH/VUID/Validation Error matches. The temporary emulator
ended. This turn changed documentation only; no rebuild was needed.

## Bounded upload observation and spatial controls (2026-10-31)

The user requested upload measurement, striped-world-texture investigation and
control testing together. Frame profiling now also observes immutable mapped
vertex/index payloads, with at most64 retained pointers and16MiB hashed per
GPU submission. Length, vertex/index boundary, index type, hash and full byte
equality must agree. No hash or geometry is logged. Pointers are discarded
before upload-page retirement; CPU temporary uploads and disabled profiling
are excluded. Report counters reset with timing windows and mode switches.
`upload_probe_us` is inclusive diagnostic overhead, not an optimization.

Real client run-29ls1ysx completed600seconds with exit 0, cleanup, activity
observation and guest finalizers complete. No RBXCRASH/VUID/Validation Error
markers were found. Existing standalone runner/controller were used because
the Orbis client has no MCP endpoint. The earlier run-ibhywmze was interrupted
after an accidental overlap with the previous pixel probe; it is excluded
from client/timing evidence.

Capture-free world windows150,210,270,300,330,360 (before the later rebuild)
contain65873 draws and8,796,953,440 upload bytes. The bounded observer checked
20,330 draws/3,019,916,000 bytes (34.33% byte coverage) and found3970 exact
matches/39,609,428 bytes:1.31% of checked bytes,0.45% of all bytes. The total
observer time was635,096us over these180 presentations. These are coverage
and payload counts, not gameplay FPS or a cache speedup. The64-entry bound
and16MiB prefix bias mean this is a lower bound on duplicates, not proof that
a larger or differently sampled cache could not help. No vertex cache or
budget increase was introduced. Raw numeric rows remain ignored in
`build/upload-observe-results.json`.

World signs remain striped while screen menus remain legible. An owned native
fixture renders four spatially distinct colour quadrants to130x66 and256x128
textures, then samples them into a64x64 target. Sixteen samples per case test
both ordinary and perspective-correct interpolation (varying clip W).
run-oyf0jh_5 passes all64 pixels and the full existing pixel suite, with
guest_pass/cleanup true (runner exit-15 after PASS). This disproves the simple
RT pitch/projective cases tested; it does not establish that the actual
world-sign shaders, formats or sampling paths are correct.

The upload fixture also verifies513 observed direct draws with510 exact
duplicates per direct round, zero temporary-copy observations, cleared
retirement references and disabled-profiling counters. Existing alternating
colour/uniform pixel checks still pass.86/86 host tests passed.

Control evidence from this same client run is recorded in runtime/GAMEPLAY_KEYS.md.
The remaining visual problem requires identifying the affected draw/program
and its actual texture/attribute layout; generic pitch or UV fixes are not
justified by the passing spatial control. Physical PS4 remains untested.

Final fixture adds a second varying layout: UV uses `.yw` of a vec4 while
`.xz` and a separate vec2 carry independently checked constants.
run-gnc97odq passes all128 spatial samples across both layouts, both sizes
and both projection modes, plus the exact-duplicate observer checks and the
complete existing native pixel suite. This further narrows the tested
interpolation cases without resolving world signs.

## Descriptor capacity experiment (2026-10-31)

After the WQM graphics fix, run-u4ndpib4 shows the original horse-scene signs
correctly. With600 pointer events over 60 seconds, two full windows without
readbacks contain60 presentations in26.105852seconds (2.298/s). Descriptor
allocation/retirement consumes about19percent of those windows. This is the
input-driven baseline; startup presentation totals are not used.

The existing128-set cache can be expanded to512 in the profiling build for a
bounded same-scene comparison. Only completed submissions enter the cache;
layout identity and full binding rewrites remain required. Shrinking trims
retired entries after GPU completion. Each native resource table rounds to
64KiB, so the retained table ceiling rises from8MiB to32MiB, plus pool/set
metadata. This is an explicit24MiB tradeoff, not an unbounded cache.

Native run-07tfsi7w passes the full pixel suite, including512 cached sets,
128 cached sets, reuse with changing uniforms, disabled-cache controls and
the WQM regression.86 host tests pass serially. The initial parallel run had
one android_poll failure at guest line135 (empty TCP poll); its isolated
repeat and full serial suite passed. No causal connection to graphics is
established. Release build and1885 Rust tests pass.

Same-scene A/B/A/B run-m_kreljy used750 pointer events per75second phase
(10Hz), Vulkan validation and frame profiling enabled, no captures during the
phases. Excluding partial/transition windows and any readback calls:

| Phase | Retained limit | Complete windows | Active presentations/s | Descriptor allocation + retirement ms/frame |
| --- | ---: | ---: | ---: | ---: |
| A1 |128|5|2.677|40.934|
| B1 |512|7|3.265|0.087|
| A2 |128|6|3.106|38.856|
| B2 |512|6|3.156|0.099|

The512 phases retain306–335 entries, so128 was insufficient. Between accepted
window endpoints, A phases miss20260/24868 times; B phases miss2/3 times.
Raw numeric evidence: build/descriptor-capacity-abab.json. This establishes
the repeatable reduction in descriptor work. Total throughput does not show
a repeatable fixed percentage improvement: scene draw count and other costs
vary, and A2 nearly reaches B2. Do not claim a general FPS speedup or playability.
The final frame still renders readable signs and the avatar.

The final default is512, bounded to32MiB of resource tables plus metadata;
retention is demand-driven, not a32MiB preallocation. In profiling mode only,
create data/cordial-descriptor-cache-compact to select the128 rollback and
remove it to restore512. Mode acknowledgements reset timing windows. The
experimental measured binary used the inverse expanded marker; production
uses compact so normal unprofiled launches receive the verified reuse capacity.
Existing disabled-cache control remains available. Cumulative reuse/miss/
eviction counters and current count/limit are included in timing rows.

Remaining B-phase costs per frame: texture snapshot handling54–60ms, vertex
packing54–62ms and submission wait66–67ms. These timings are nested within
other phase totals and must not be added to them. Next quantify texture-cache
misses/budget rejection and native CPU work, with a validation-disabled control
before treating these diagnostic rates as normal interactive performance.

The600second A/B/A/B run exits0 with guest PASS and complete observation,
finalizers and cleanup. No validation/crash markers were found.

Final default-capacity client run-_qxb0f6l disables Vulkan validation but keeps
frame profiling. With 600 pointer events over 60 seconds (10 Hz), four complete
readback-free windows contain 120 presentations in 46.495830 seconds: 2.581/s.
The workload is different: 424.6 draws/frame versus 252.8–272.9 in A/B/A/B, so
this does not measure validation overhead or a direct before/after speedup.
Per frame: packing 98.72 ms, texture snapshots 68.30 ms, submission wait 49.53 ms,
descriptor allocation/retirement 4.70 ms. The port remains slow without Vulkan
validation. The local avatar was absent in this startup, a previously observed
intermittent issue; do not count this run as movement acceptance.

The 240-second observation completes with guest PASS, finalizers and cleanup;
runner exit -15 follows the completed markers. No crash marker was found.
A compact-marker toggle attempted after the deadline was not acknowledged and
is not used as control evidence. Its marker was removed. Earlier A/B/A/B is
the measured capacity-change evidence. No fresh post-measurement screenshot
was obtained in this last run; the prior capture remains the visual evidence.

Final native suite run-2zidcsek passes with the default 512 capacity restored
after the explicit 512/128/disabled controls, so subsequent pixel tests exercise
the production default. Cleanup completes, with no validation/crash markers.
Earlier default build run-408x1bz_ also passed; it predates only that test-state
restoration. The final client executable is the one used by run-_qxb0f6l.


## 2026-11-01: replace unused texture snapshots within the existing budget

Persistent sampled-texture snapshots previously retained the first valid images
that filled 128 slots / 32 MiB. Later scene textures could be rebuilt every
submission even when most retained bytes were unused by that submission.
Observation run-p398v9hz recorded 33,537,024 retained bytes, of which
26,455,296 were unused by the last completed submission at frame 360, and
10,087 cumulative budget rejections. Unused does not mean permanently obsolete
or identify which assets own those bytes.

Admission now preflights both slots and bytes, then replaces the least recently
used eligible owners after GPU completion. Owners used by that submission are
protected. A source that cannot fit does not cause partial eviction. The GL
source stays alive and can be sampled again; revisions and sampler matching
remain unchanged. The 128-slot / 32 MiB caps are unchanged.

Profiling adds cumulative cache hits, snapshot builds, reuse, rejection and
eviction counters, plus current retained/unused bytes. Builds include sampler
views and are not uploaded-byte counts. With frame profiling enabled, the
private marker `cordial-texture-cache-keep-first` selects the previous policy;
removing it restores replacement and resets the timing window. A repaired cache
is not restored to its original stale contents by re-enabling that marker, so
an A/B/A switch would not establish reversible whole-frame performance.

Native run-ilzbhhf4 passes the complete integer_vertex_probe with Vulkan
validation and cleanup. Its new pressure fixture fills the budget with 32 own
red textures, then samples a new green texture. Old policy builds once in both
rounds; replacement builds once then zero times, with one eviction and exact
green pixels. Sampling the evicted red source again remains correct. Earlier
fixture failures were direct readback without glFinish and assuming an empty
present retired deleted owners; both test sequencing errors are corrected.
87 host tests pass, including byte/slot pressure, current-submission protection,
oldest selection, oversized admission and keep-first control. Linux release
build and all 1,885 Rust tests pass (38 ignored).

This is the standalone native Orbis path: run-emulator.py/control-client.py are
used because it has no Cordial MCP endpoint. Donor SDK/compiler and emulator
sources are unchanged. Proprietary assets, images, session state and generated
run artifacts remain local. No physical PS4 performance claim is made.


Same-process real-client comparison run-s4af3ek8 reached Steal a Wild Horse
with avatar, world and readable signs visible before and after the switch.
Three 60-second periods each delivered 600 pointer moves (10 Hz); no capture
was requested during them. First partial windows and any reported readback
windows are excluded. Vulkan validation was disabled for these timings.

| Policy / phase | Accepted frames | Presentations/s | Texture ms/frame | Pack ms/frame | Draws/frame | Snapshot builds/frame* |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Keep first | 180 | 3.085 | 58.38 | 83.96 | 325.32 | 27.48 |
| Replace unused | 120 | 3.377 | 35.93 | 88.51 | 328.60 | 19.20 |
| Replace unused repeat | 180 | 3.350 | 35.88 | 88.31 | 325.53 | 18.49 |

*Build rates use differences between cumulative counters, excluding the first
accepted row. Inclusive phase times must not be summed. This is one live scene,
not a fixed-rate replay or general FPS promise. Both candidate periods retain
about 38.5% less texture time and 8.6–9.4% greater presentation rate than the
baseline. Retained unused bytes fell from 20,089,088 to 110,592; total retained
bytes remain below 32 MiB. Some working textures still fail admission under the
budget, so this does not eliminate all rebuilding. Vertex packing remains the
larger measured per-frame phase, and approximately 3.35 presentations/s remains
far from playable. The prior intermittent missing-avatar symptom is not claimed
fixed by this cache change.

The 420-second comparison run completed observation and guest finalizers,
exited 0 and cleaned up successfully. No RBXCRASH marker was found.


## 2026-11-01: exact-format vertex attribute packing

Validated enabled attributes whose source already matches the packed width and
representation now use fixed-width copies. Float-to-float and 32-bit integer
inputs retain their exact bits, including unaligned sources. Per-attribute
loops remove the per-vertex component/type dispatch. Only non-divisor inputs
with matching row counts qualify; mixed draws retain the scalar conversion,
normalization, constants, component padding and instanced-row paths where needed.
All source ranges are validated before any output writes. Upload lifetime,
vertex IDs, memory caps and immutable GPU snapshots are unchanged.

The profiling-only marker `cordial-pack-scalar` selects the generic path for
same-process comparisons; removing it restores exact-format copies. Changes
reset the frame timing window. `pack_exact_bytes` counts cumulative bytes copied
by the exact-format path while profiling is enabled, not cache reuse or avoided
upload bytes. There is no new cache.

Native run-5atds8gi passes the complete GPU suite with Vulkan validation and
cleanup. A new byte-comparison test covers all four component widths, 33 rows,
unaligned padded sources, float/integer representations, mixed normalized
attributes, disabled constants, divisors and missing components. Existing GPU
pixel tests exercise the default fast path, including signed/unsigned formats,
instancing and immutable source snapshots. All 87 host tests and 1,885 Rust
tests pass (38 ignored); the Linux release build also passes.

As with the texture work, the standalone Orbis runner/control client is used
because this executable has no Cordial MCP endpoint. Captures and private
session artifacts remain local; donor SDK/compiler/emulator sources are
unchanged. This does not establish physical PS4 performance.


Live comparison run-5yy42me5 reached Steal a Wild Horse with the avatar and
readable signs visible before and after. Scalar/exact/scalar/exact phases each
sent 600 pointer moves over 60 seconds. No capture was requested during these
phases; first partial windows and reported readback windows are excluded.
Vulkan validation was disabled for timing. The default texture replacement and
512 descriptor capacity were unchanged throughout.

| Phase | Frames | Presents/s | Pack ms/frame | Upload MB/frame | Pack ms/upload MB | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Scalar 1 | 150 | 3.419 | 83.55 | 45.34 | 1.843 | 328.22 |
| Exact 1 | 150 | 3.443 | 73.42 | 45.42 | 1.616 | 326.17 |
| Scalar 2 | 120 | 3.416 | 79.83 | 42.45 | 1.880 | 332.52 |
| Exact 2 | 150 | 3.332 | 81.81 | 50.49 | 1.620 | 356.55 |

MB means decimal million bytes; upload volume includes vertex and index payload,
so this normalization is a workload indicator, not pure vertex throughput.
The exact path copied approximately 8.93 / 9.99 MB per frame in the two exact
phases, with no increase in retained memory. Normalized pack cost is lower in
both phases (12.3% / 13.8% versus their preceding scalar phase), but the last
phase also draws more geometry. Whole-frame performance is NOT established
improved: presentation rates overlap and remain around 3.3–3.4/s. This live
scene is not a deterministic replay. More work remains in generic conversions
and dense-prefix packing; changing the latter must preserve gl_VertexID and
snapshot lifetime. No new claim of playability or console performance.


Validation caveat: run-5atds8gi's guest suite passes, but its emulator.log
around line 56286 contains UNASSIGNED-Threading-MultipleThreads-Write for the
GpuComm/Present command pool/buffer and
VUID-vkCmdCopyBuffer-commandBuffer-recording during resource teardown.
This was discovered in the final log audit; cause remains unresolved. It is
not a clean Vulkan validation result. The real-client 480-second run completed
observation/finalizers, exited 0 and cleaned up; no RBXCRASH marker was found.
Work paused at the user's request after documenting this remaining issue.


## 2026-11-02: skip conversion of unused leading vertices

Indexed draws already scan the element list for the largest index. They now
also find the smallest index. Array draws use their existing first vertex.
Packing skips enabled non-divisor attribute rows before that minimum. The
original dense upload size, indices, vertex IDs and GPU binding offsets stay
unchanged. Unused leading bytes are zeroed for deterministic captures/hashing;
instance attributes and constants are then filled normally, including rows
below the smallest vertex index. This saves CPU conversion work, not upload
allocation size. Gaps between referenced indices are not optimized here.
Generic fallback packing traverses one attribute at a time so skipped rows
need not execute its component/type loop. All sources still validate first.

The private profiling marker `cordial-pack-full-prefix` restores full prefix
packing for same-process controls. `pack_prefix_bytes` is a cumulative count
of enabled per-vertex output bytes whose conversion was skipped; it does not
claim avoided GPU transfers or allocations. Both policies use the new loop
ordering. Existing exact-format copies remain enabled in the comparison.

Native run-dwhmpjbv passes the complete GPU suite. Added GPU cases compare
full/skipped prefix with scalar/exact packing, float/short conversion, indexed
and nonzero-first arrays, divisors 1/2, and instance counts both below and above
the vertex count. Pixels verify instance rows and original vertex IDs.
All 87 host tests and 1,885 Rust tests pass (38 ignored); release build passes.

The unchanged-build restart run-lnazlocf and candidate run-dwhmpjbv both pass
with no VUID or threading validation messages found. The earlier teardown
validation race in run-5atds8gi remains unresolved/intermittent; these clean
runs do not establish that it is fixed. Emulator sources were inspected only,
and existing emulator checkout modifications were preserved.


Live comparison run-ldja_x8f used full/skipped/full/skipped prefix phases,
600 pointer moves over 60 seconds each, with no requested captures during timing.
First partial windows and reported readback windows are excluded; both policies
use the same attribute-major fallback loop. Vulkan validation was disabled.

| Phase | Frames | Presents/s | Pack ms/frame | Draws/frame | Upload MB/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Full 1 | 270 | 4.835 | 37.87 | 295.71 | 23.94 |
| Skip 1 | 240 | 5.147 | 17.57 | 299.71 | 24.99 |
| Full 2 | 240 | 4.752 | 38.54 | 296.17 | 23.94 |
| Skip 2 | 240 | 4.743 | 21.63 | 320.79 | 32.47 |

Pack time falls 43.9–53.6% against the preceding full-prefix phase, even with
more geometry in the last phase. Whole-frame speedup is not consistently
established: first pair improves 6.5%, second is roughly unchanged. This is a
live scene, not a deterministic replay. Textures cost 35–37 ms/frame and fence
wait 31–34 ms in these windows; upload allocation size remains unchanged.
The 480-second run completed observation/finalizers, exited 0 and cleaned up.
The post-measurement capture request arrived after shutdown and was refused;
its stale pre-measurement image is not used as after-state evidence.


Default-policy run-25pcaofo started with frame profiling disabled and reached
the horse scene. A successful fresh capture shows the avatar, world and readable
signs (`build/vertex-prefix-default.png`); the leaderboard is still open in that
capture. A later capture request after shutdown was refused and did not replace
that image. This 180-second run completed observation/finalizers; the runner then
cleaned up successfully with emulator exit -15 (SIGTERM), not a natural exit 0. No RBXCRASH marker found in either client log. No console test.


## 2026-11-02: bounded reuse of completed upload pages

Completed submissions previously freed all mapped upload pages. The native
experimental allocator can retain only standard 1 MiB pages up to 32 MiB after GPU completion,
resetting their reservation offsets for reuse. Larger pages are still freed.
This increases retained memory between frames; it does not increase the existing
256 MiB total reservation/payload limits or 256-page limit. When a new allocation
needs room, only pages unused by the current submission can be reclaimed.
Every reservation marks its page used; active snapshots keep their own handles
and offsets, and all pages are destroyed on context teardown/reset.

Default behavior remains release-all retirement because reuse regressed in
shadPS4. The profiling-only marker `cordial-upload-pages-retain` opts into
retention; removing it restores the default. Policy changes reset timing windows. Cumulative page creates/reuses
and current reserved bytes/count are reported without pointer or payload data.
A reuse counts the first reservation into a previously retained page, not a
cache hit on vertex contents. Upload data is still packed/written each draw.

Native direct-upload tests alternate transient/retained/transient phases and
check immutable red/green pixels. A retained repeat creates zero new pages;
transient repeats allocate again and leave zero reserved bytes. An additional
allocator test retains 32 MiB, then reclaims it for a 256 MiB allocation, refuses
another byte while that allocation is active, and frees the oversized page at
retirement. Existing continuation and retired-address read-only remapping tests
also remain required. All 87 host tests and 1,885 Rust tests pass (38 ignored),
and the Linux release build passes.

The standalone Orbis path has no MCP endpoint, so the existing native runner
and control client are used. SDK/donor/compiler/emulator sources are unchanged.
Captures, client inputs and session state remain private/local; no console claim.


Same-scene experiment run-ijz3o1d_ used transient/reuse/transient/reuse, with
600 pointer events over 60 seconds per phase. First partial windows and reported
readback windows are excluded. The experimental build used the inverse marker
`cordial-upload-pages-transient`; the final build instead makes reuse opt-in.

| Phase | Frames | Presents/s | Pack ms/frame | Page retirement ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Transient 1 | 270 | 4.638 | 24.43 | 10.87 | 296.46 |
| Reuse 1 | 90 | 2.569 | 205.70 | 2.19 | 295.67 |
| Transient 2 | 210 | 4.502 | 25.84 | 11.87 | 298.79 |
| Reuse 2 | 120 | 2.498 | 210.09 | 2.36 | 296.01 |

Reuse is a repeatable regression here despite less allocation/free work. It
retained 32 MiB and reduced new pages from about 39–41 to 7–12 per frame, but CPU
packing into reused mappings became much slower. A fresh capture after all
four phases shows avatar/world/signs correctly. The 600-second observation and
guest finalizers completed; emulator exit 0, cleanup complete.

A separate 15-second cpu-clock:u perf sample after the timing phases captured
2,379 samples, none lost. Its user-space aggregate includes BufferCache/
Rasterizer InvalidateMemory (~1.43%), PageManager::Impl::Protect (~0.88%) and
__mprotect (~0.59%). This supports inspecting write tracking but does NOT
establish those operations explain the full wall-time increase: kernel fault
handling is excluded and guest stacks are incomplete. Local artifacts:
`build/upload-pages-perf.data`, `build/upload-pages-perf-report.txt`.

Read-only inspection found PageManager's write fault invalidates an 8-byte
range; mapped-range protection iterates `(mapped_ranges & range)`, constructing
a temporary interval set under a read lock. Next investigation: quantify fault
frequency/cost and test an allocation-free intersection traversal while
preserving live-mapping boundaries and GPU writeback semantics. No emulator
change was made; no protection was disabled. Retention remains opt-in until a
controlled comparison actually demonstrates a benefit. The earlier intermittent
emulator teardown validation issue remains a separate unresolved finding.

Final-default native run-cvyp_z_r passes the full suite and cleanup, including
the explicit transient-default assertion and opt-in pressure/pixel tests.
All 87 host tests pass again after the default change.

## Follow-up: write-watch sampling and idle CPU polling

The no-copy emulator investigation continued with page-fault/CPU sampling.
Reuse still loses to transient pages. A separate background looper was found
spinning on empty zero-timeout polls; it now uses desktop Cordial's startup-gated
idle relief. See [measurements and limits](../runtime/IDLE_LOOPER.md). Memory
protection and GPU writeback have not been relaxed.

## 2026-11-02: fresh post-idle profile and bounded texture-cache experiment

Baseline run-u98etinu used the idle-loop fix and transient upload pages. Two
45-second, 10 Hz pointer-driven periods gave 4.376 and 4.624 presentations/s,
1.386 and 1.407 measured process CPU cores, pack 23.75/22.71 ms, texture
41.67/39.21 ms, fence wait 33.15/33.16 ms and inclusive present 69.84/69.99 ms.
Timings are nested, not additive. The final capture shows avatar, sky and UI;
the initial incomplete sky resolved. This does not resolve the prior intermittent
missing-avatar startup. The 600-second run completed finalizers, exit 0 and cleanup.

A separate 20-second user-space CPU stack sample captured 3,710 samples with
no losses. Host presenter work was 12.70% inclusive; individual memcpy/memset
stores, allocation/map traversal and texture upload/lookup also remain visible.
It does not measure kernel time or establish a single cause for the whole frame.
Private perf data and screenshots remain under ignored build/post-idle-*.

The immutable texture cache held 60–61 entries and 33,472,512–33,474,560 bytes
against its 32 MiB ceiling. Differences of cumulative counters over full
windows show 8.55–9.08 texture builds/frame and 5.20–5.47 budget rejections/frame.
These are counter deltas, not sums of cumulative totals.

The verified default is now a bounded 64 MiB cache. With frame profiling on,
`/data/cordial-texture-cache-compact` selects the previous 32 MiB policy; remove
it to restore 64 MiB. Slot count remains 128, upload-page reuse remains off,
and current-submission owners still cannot be evicted to admit another texture.
Shrinking takes effect at the next completed frame, releasing oldest cache
owners only after GPU completion.
Admission explicitly rejects an over-budget cache before subtraction, avoiding
unsigned underflow while a shrink is pending. The peak remains bounded to
64 MiB, including the transition back to 32 MiB.

87 host tests pass, including larger-budget slot/byte pressure, atomic admission
and shrinking. Native run-384anr03 passes the full GPU suite with Vulkan
validation enabled, no VUID/threading diagnostics found, cleanup complete.
Its pixel fixture fills a 33 MiB texture set, checks a second 64 MiB-cache pass
builds no new textures, then shrinks to 32 MiB while preserving sampled green
pixels and re-uploading an evicted red source correctly. Cordial release and
1,885 Rust tests pass (38 ignored). No physical PS4 performance result.

Same-process run-mbzvebkb used 450 pointer moves per 45-second phase, with idle
backoff enabled and transient uploads throughout. The comparison binary used
32 MiB by default and `cordial-texture-cache-large` for 64 MiB; the final default
and compact rollback marker above were selected after this comparison.

| Cache | Frames | Presentations/s | Texture ms/frame | Builds/frame | Cached MiB |
|---|---:|---:|---:|---:|---:|
| 32 MiB A1 | 210 | 4.697 | 35.56 | 7.41 | 30.79 |
| 64 MiB B1 | 210 | 5.861 | 16.92 | 4.24 | 53.48 |
| 32 MiB A2 | 180 | 4.972 | 37.63 | 8.78 | 30.46 |
| 64 MiB B2 | 210 | 5.840 | 17.09 | 4.21 | 53.46 |

Readback/first partial windows are excluded. Draw counts were 319–325/frame.
The paired improvement is about 17–25%; it is a repeated live workload result,
not a universal FPS promise. Process CPU remained 1.34–1.41 cores; the benefit
is more completed frames and less repeated texture work. Budget rejections fell
to one/frame at 64 MiB. The final fresh capture shows avatar, sky and readable
UI, but this is still about 6 FPS, not accepted playability. Runtime shrink
restored cache usage below 32 MiB after the final comparison. Both caps pass
ownership/pixel tests; the larger policy trades up to 32 MiB extra retained
GPU memory for fewer allocations/uploads.

Next: distinguish the remaining texture uploads (roughly four/frame) from
unavoidable changing content before increasing retention again; also separate
host-present wait and GPU fence wait from CPU render work. Do not relax GPU
completion or memory protections to remove those waits. Local evidence is
build/texture-budget-summary.json and the phase/capture/log files beside it.

Final-default native run-0uyijxtm passes the full GPU suite with validation and
cleanup; no VUID/threading diagnostics found. The fixture explicitly asserts
the 64 MiB default before testing both policies and restores it afterwards.
All 87 host tests pass again after promotion.

Final-default client run-pw0kfof9 starts without texture-budget markers and
records policy large=1 throughout the measured period: 450 pointer events in
45 seconds, 240 accepted frames, 5.755 presentations/s and 15.67 ms/frame
texture work. Last cache gauge is 63,584,768 bytes (60.64 MiB), below the cap.
Its fresh capture shows avatar, sky and UI. This is a separate live workload,
so use the same-process comparison above for the improvement estimate.

Comparison run-mbzvebkb completed 600 seconds, guest finalizers, emulator exit 0
and cleanup. Final-default run-pw0kfof9 completed 240 seconds, guest finalizers
and cleanup; the runner then terminated its emulator with -15.

## 2026-11-05: bounded CPU cache for packed vertices

The default policy enables a CPU-only cache of packed vertex payloads.
The profiling marker `cordial-packed-cache-disable` restores uncached packing. It admits 64 KiB–8 MiB payloads, up to 512 entries and
64 MiB of payload storage plus bounded key metadata. The existing per-draw GPU
snapshot, upload budget, index generation and fence retirement are unchanged.
There is no persistent GPU buffer reuse in this change.

Keys include the active attribute objects/layouts/constants, shader input
components/types, vertex and instance counts, first used vertex and diagnostic
packing policy. BufferData/SubData/CopyBufferSubData, committed mapping writes,
explicit flushes and final object collection invalidate matching entries.
Deleted buffers retained by inactive VAOs keep their identity; reuse of a name
cannot alias the old object. Cache allocation failure falls back to direct
packing. Disabling caching frees the CPU cache after the completed frame.

The native fixture compares cached bytes with uncached packing, changes each
source through the write APIs, checks mapping rejection before cache lookup,
and exercises constants, layouts, instance divisors, reused names and inactive
VAOs. Separate slot and byte pressure checks fill 512 entries and 64 MiB, then
force replacement. GPU pixels check cross-frame reuse and a source mutation
after queuing an earlier draw; the queued old draw remains unchanged and the
next draw sees the new value. run-xxngspqz passes the full native fixture with
Vulkan validation and cleanup. No VUID/threading errors were found.

An initial 64-entry cache was rejected: run-77hiwmkj measured off/on/off/on at
3.750/3.204/3.398/2.741 presentations/s and 59.87/128.24/63.81/131.47 ms packing
per frame. All phases used 45 seconds of 10 Hz pointer input in Horse Trials:
Eventing. Enabled phases had zero hits, despite retaining only 13–14 MiB;
entry pressure caused repeated allocation/packing. The complete 600-second
observation finished, finalizers ran, emulator exit 0 and cleanup completed.
This is evidence against the small cache, not an accepted optimization.
Exact binary: `build/packed-cache-64-client.elf`; measurements:
`build/packed-cache-64-summary.json` and `build/packed-cache-{off1,on1,off2,on2}.json`.

The 512-entry variant retains the same payload budget. Its runtime comparison
is recorded separately under `build/packed-cache-512-*` so the rejected build
and its measurements are not overwritten. Physical PS4 remains untested.

The 512-entry comparison run-2t1nqd3j gives off/on/off/on:
3.677/4.047/3.609/3.752 presentations/s, with packing
60.03/26.68/64.73/27.86 ms/frame. Each phase has 450 pointer moves over
45 seconds (10 Hz). Accepted complete, non-readback windows contain
150/150/120/90 frames. The latter three periods have about 426 draws/frame;
the first has 393. Enabled cache occupancy is 34,290,680 bytes. The two enabled
periods have 22,311/11,156 hits and 755/420 misses in the counter-difference
windows. Vertex packing falls 55.6–57.0%; the observed overall gain is only
4.0–10.0%, with varying texture/present costs. This is a live same-process
comparison, not a universal frame-rate claim. Fresh captures show the world
and avatar; a subsequent W input with caching enabled changes the view.

The comparison executable is `build/packed-cache-512-client.elf` and used the
opt-in marker `cordial-packed-cache`. The final default reverses the marker
policy: only `cordial-packed-cache-disable` disables caching. Do not use the
comparison marker as a control with the final build. The 0.01 PKG remains the
original hardware-test candidate; it was not rebuilt with this change.

Final-default run-gkpmn3i6 passes the full native GPU fixture with validation
and cleanup; no VUID/threading diagnostics found. The fixture asserts that the
cache is enabled by default. All 88 host tests pass; Rust release and 1,885
workspace tests pass (38 ignored). Comparison run-2t1nqd3j completes 480 seconds,
finalizers, exit 0 and cleanup. Final-default client run-71minayz confirms
cache=1 without markers, retained bytes 45,407,296 and 33,467 cumulative hits
in its last timing window. Home and the game's avatar/menu are freshly captured.
The 240-second observation/finalizers and cleanup finish (runner -15).
A late extra input observer times out at shutdown and supplies no accepted
performance sample; the four-period comparison remains the timing evidence.

## Optional persistent GPU copies of packed vertices (2026-11-05)

The CPU cache now assigns monotonically increasing tokens to immutable entries.
An optional Vulkan mirror binds those entries directly across completed frames,
without another CPU memcpy into a per-draw upload page. Index and uniform data
still use the existing snapshot allocator. The mirror has 512 slots and an
independent 64 MiB limit charged by actual Vulkan memory requirements, including
alignment. Only completed, unused entries can be evicted. Unsupported memory
or optional allocation pressure falls back without changing the GL error.

Source writes and CPU-cache replacement invalidate the corresponding GPU token.
Invalidation never destroys memory referenced by recorded draws. The existing
completed-command snapshot retirement gate clears the used flags, then retires
invalid entries. Shader layout, source objects and packing policy remain part
of the CPU key. Source validation precedes lookup, and diagnostic draw capture
uses the original upload path. Preflight remains conservative: it budgets the
uncached payload before any new binding. Token exhaustion falls back rather
than reusing an identity. Cached non-indexed draws may allocate no transient
vertex/index snapshot at all; uniform/texture snapshots retain their own path.

Default remains off. With frame profiling, `/data/cordial-gpu-packed-cache`
enables the experiment; removing it restores ordinary per-draw GPU uploads.
CPU packed caching remains independently enabled. Timing rows report GPU cache
policy, reserved bytes, cumulative hits/uploads/bytes/fallbacks. Upload sampling
only sees transient copies, so use the new counters for retained vertex traffic.
A fallback after a GPU-cache lookup may add a second CPU lookup/hit.

Native validation runs run-gjmpdjp6 and run-trgxu7w8 pass the complete integer
vertex fixture with cleanup; neither emits Vulkan VUID/threading diagnostics.
The latter includes cached non-indexed draws. Tests check exact pixel values
across frames, source mutation and CPU-cache clear after a queued draw. Eight
live 8 MiB bindings fill the GPU budget; the ninth safely falls back. Explicit
retirement cannot reclaim live bindings; completed entries permit replacement,
and final retirement returns reserved bytes to zero. All 88 host tests, Rust
release and 1,885 workspace tests pass (38 ignored).

The standalone Orbis process has no Cordial MCP endpoint. The existing file
control runner and 10 Hz pointer measurement harness are used to compare
same-process off/on/off/on windows, without compositor input or engine injection.
The original 0.01 PS4 package is untouched; no physical PS4 result is implied.

Initial client run-ktbkg0he crashes during the game-menu to world transition,
with GPU caching still disabled and zero GPU entries/uploads/hits. The emulator
reports PC 0 reading address 0; its core backtrace has caller return address
0x203d099e2 in the client. No cache performance sample was taken. The local
private stack capture is `build/gpu-packed-crash-stacks.log`; the exact candidate
and control hashes are in `build/gpu-packed-crash-evidence.json`. Do not infer a
missing API or declare the new code exonerated from this single stack.

Control run-ibjfwf6s uses the exact earlier final-default eboot from run-71minayz,
in an isolated staging directory. It reaches the world/avatar/tutorial, completes
240 seconds, finalizers and cleanup (runner -15). The initial candidate crash
therefore remains an unresolved stability finding; native fixture success does
not erase it. The original candidate is retried only after inspecting its core
and completing this old-binary control.

Repeat candidate run-s5lr53fo reaches the world successfully with caching off,
then completes four 45-second periods with 450 pointer moves each. No builds or
captures run during the timing windows. CPU caching stays on throughout.

| GPU mirror | Accepted frames | Presentations/s | Pack ms/frame | Texture ms/frame | Present ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off 1 | 150 | 4.305 | 25.50 | 23.80 | 78.44 |
| On 1 | 180 | 4.814 | 12.49 | 39.49 | 59.43 |
| Off 2 | 120 | 3.916 | 25.70 | 39.37 | 80.28 |
| On 2 | 150 | 4.687 | 12.77 | 40.28 | 62.76 |

Packing falls 50.3–51.0%, with observed profiled presentation-rate gains of
11.8% and 19.7% against the immediately preceding off periods. Draw counts are
432–437/frame. Enabled GPU reserved bytes are 31,984,584 and 33,419,472; no
allocation fallbacks occur. Counter-difference windows contain 27,270/27,672
hits and 1,491/1,444 uploads. The cumulative-counter windows exclude the first
accepted timing row; retain their frame counts from the JSON when comparing.

These are profiled results: upload-probe overhead also falls from 4.12/4.23 to
1.12/1.14 ms/frame. The existing sampler reports about 37.9 MB/frame off and
5.0 MB/frame on, but does not include the cached draws' separate index uploads
or the initial persistent GPU copies. Those numbers are not total GPU traffic.
The large texture-cost change in the first pair and varying present cost limit
any universal FPS claim. This remains below five presentations/s.

Fresh before/after captures with the GPU cache enabled show the world/avatar,
and a one-second W press with keepalive visibly moves the character/view.
Artifacts: `build/gpu-packed-client.elf`, `build/gpu-packed-summary.json`,
`build/gpu-packed-{off1,on1,off2,on2}.json`, `build/measure-gpu-packed.py` and
`build/gpu-packed-enabled-{before,after}-move.png`. The unchanged retry succeeds,
but it does not explain the first transition crash. Keep the mirror opt-in.

Repeat run-s5lr53fo completes its 420-second observation, guest finalizers,
emulator exit 0 and cleanup, with GPU caching enabled at shutdown. No temporary
processes from these tests remain; the unrelated emulator instance is untouched.

## Frame presentation decomposition (2026-11-05)

Frame profiling now separates `acquire`, `acquire_wait`, `command_end`,
`queue_submit`, `query_complete`, `present_submit` and `queue_present`.
These are host monotonic wall times around the existing operations. There are
no new submissions, fence changes or resource-lifetime changes.

Interpret the nesting explicitly:

- `present` contains `present_submit` (only if still recording), actual
  `queue_present`, and the existing frame-discard `retire` scope.
- `submit` contains command ending when needed, queue submission, the existing
  frame fence `wait`, and query completion. It also includes submissions made
  for glFinish/readback/continuation outside presentation.
- `begin` includes acquisition and its fence wait for a new image, or resource
  retirement when resuming a completed submission on the same acquired image.
- Texture upload waits remain separate inside the texture/uniform path. Frame
  queue submission counters do not count texture-internal queue submissions.

Do not sum parents and children. A long fence wait is not a measurement of GPU
execution time; scheduling and emulation can contribute. Likewise, elapsed
interval minus inclusive GL time is not automatically engine CPU time.
The name table has a compile-time enum-size check. Native fixture assertions
cover acquire/present counts, matched submissions/waits/query completion,
readback presentation without resubmission, normal presentation with submission,
and unchanged timing when disabled. The fixture explicitly completes any frame
inherited from its preceding test before counting acquisitions.

The first fixture run (run-h4l38ftp) failed its new exact acquire-count assertion
because that inherited frame had not been completed before starting counters.
Pixel checks remained successful. The corrected test establishes an idle frame
boundary; no runtime synchronization fix was needed.

Native run-4dab0nef passes the complete fixture with Vulkan validation and
cleanup. No VUID/threading diagnostics were found. The measurement-only build
also passes 88 host tests, Rust release and 1,885 tests (38 ignored).

Game run-zjwlvliw uses 45-second/450-pointer-event windows in Horse Trials:
Eventing. With CPU caching on and the GPU mirror off, 120 accepted frames give
3.546 presentations/s: queue-present 59.93 ms/frame, retirement 27.55 ms,
submission fence 40.08 ms and textures 48.76 ms. `present_submit` is zero:
the frame was already submitted before presentation. Queue submit itself takes
0.134 ms and acquisition/wait are below 0.001 ms. Inclusive present is 87.48 ms;
queue-present plus retirement explain it within 0.001 ms/frame.

Enabling the GPU mirror gives 150 frames at 4.582 presentations/s: queue-present
47.29 ms, retirement 18.06 ms, frame fence 30.06 ms, textures 41.08 ms. Upload-page
retirement falls to 2.55 ms; that is no longer the main target. Descriptor
allocation plus retirement remains 20.08 ms, with the 512-entry cache full:
66.73 misses AND evictions/frame in the counter-difference window.

A diagnostic disable/re-enable clears only the descriptor cache, retaining the
same capacity and GPU policy. The next 180-frame window gives 5.118/s and
0.151 ms descriptor work; a further 150-frame window gives 4.987/s and 0.153 ms.
Draw counts remain 425–426/frame. This is a one-way cache-clear diagnostic, not
an A/B/A/B performance acceptance test. It supports stale-layout retention as
the cause of persistent allocation churn. Fresh W-input capture shows movement.
The run completes all 540 seconds, finalizers, emulator exit 0 and cleanup.
Artifacts are `build/frame-split-client.elf`, `build/frame-split-*-summary.json`
and corresponding raw timing JSONs; the standalone Orbis file-control harness
is used because it has no Cordial MCP endpoint.

Read-only inspection of the pinned donor implementation confirms that
`vk_ps4_QueuePresentKHR` calls blocking `sceGnmVideoOutSubmitFlipAndWait`, which
submits a VSYNC flip then waits on its event queue. The measurement does not
separate emulator flip processing, VSYNC and host scheduling. No flip waits or
image-ownership rules are changed here. A future asynchronous presentation
experiment needs explicit per-image lifetime/event handling and physical tests.

## Replace stale completed descriptors (2026-11-05)

At capacity, the old policy kept every earlier cached descriptor and destroyed
newly completed ones. Inactive menu layouts could therefore pin slots while
active game layouts repeatedly allocated and destroyed pools.

The cache now timestamps returned entries and replaces the oldest completed
entry when full. Taken entries are removed from the cache before reuse; queued
snapshots never become replacement candidates. Layout identity and rewriting
all shader-visible bindings remain required. Capacity remains 512 with no
increase in retained native table memory. Profiling marker
`/data/cordial-descriptor-cache-keep-first` restores the old policy without
clearing the cache. Removing it lets active layouts displace stale ones.

The native regression uses three distinct layouts and a two-entry cache. The
old policy repeatedly misses on the third layout; replacement admits it,
preserves the newer retained layout, and evicts the oldest. Readback checks
changed uniform values throughout. Existing multi-draw snapshot tests continue
to cover immutable queued descriptors and disabled-cache behavior.

Native run-zoi866o8 passes the full fixture with validation and cleanup; no
VUID/threading diagnostics were found. All 88 host tests and Rust release pass.
One parallel Rust run fails the Deno writer test with `deno is not on PATH`,
although `/usr/bin/deno` exists. Existing sandbox tests temporarily overwrite
the process PATH while the writer test checks/spawns Deno, providing a concrete
race mechanism. The complete serial workspace rerun passes 1,885 tests with
38 ignored. No unrelated plugin-test code is changed.

Candidate run-035lx3_9 starts with the keep-first rollback marker before menu
rendering, preserving natural menu-layout pollution. The world is captured
before timing. GPU caching stays on for the first three 45-second/450-move
periods; the last checks default CPU-cache-only operation.

| Descriptor policy | GPU mirror | Frames | Presentations/s | Descriptor allocation + retirement ms/frame | Misses/frame |
| --- | --- | ---: | ---: | ---: | ---: |
| Keep first | On | 180 | 4.571 | 15.532 | 50.02 |
| Replace oldest completed | On | 180 | 4.947 | 0.189 | 0.00 |
| Replacement repeat | On | 210 | 5.098 | 0.213 | 0.10 |
| Replacement default | Off | 120 | 3.955 | 0.209 | 0.00 |

Removing only the keep-first marker activates replacement without a manual
clear. Draw counts for the first three periods are 420.67/420.92/420.98 per
frame. Descriptor work drops about 98.6–98.8%; observed throughput increases
8.2–11.5% against the first period, with other costs still varying. This is an
old-to-new transition plus repeat, not reversible A/B/A/B: once stale layouts
are displaced, restoring keep-first cannot recreate that pollution. The native
regression provides the reproducible old-policy/new-policy correctness control.
The final GPU-off period verifies the default policy; it is not an isolated
comparison against the first period. Fresh default-mode W input changes the
character/view. GPU caching remains opt-in; the original transition crash has
not been explained or marked fixed.

Artifacts: `build/descriptor-replace-client.elf`,
`build/descriptor-replace-summary.json`, raw `build/frame-split-descriptor-*.json`,
`build/measure-descriptor-replacement.py`, and
`build/frame-split-replacement-{world,after-move}.png`.

Candidate run-035lx3_9 completes all 420 seconds, guest finalizers, emulator
exit 0 and cleanup in default policy. No diagnostic processes from these
runs remain. The unrelated emulator and original PS4 package are untouched.

## Optional 128 MiB texture-cache control (2026-11-06)

Default capacity remains 64 MiB. With frame profiling, marker
`/data/cordial-texture-cache-128` permits 128 MiB of retained native texture
allocations. Removing it restores 64 MiB; the existing compact marker takes
precedence and still selects 32 MiB. Shrinking happens only at completed GPU
retirement, including owners borrowed by completed snapshot records. Slot
capacity, revision/sampler keys and admission/eviction rules are unchanged.

Timing records add cumulative `texture_rejected_bytes` and
`texture_largest_reject`. These count byte-budget admission attempts and their
largest allocation, not unique textures or total GPU upload traffic. Counters
remain unchanged when profiling is disabled. Slot rejection stays separate.

Host policy tests cover 128 MiB admission/overflow, compact precedence,
128-to-64 MiB trimming and reject-byte counter behavior. Native run-9pom3wyy
passes the full fixture with Vulkan validation and cleanup, with no
VUID/threading diagnostics found. A real 66 MiB working set is retained across
frames at 128 MiB with no repeated builds, then trimmed to 64 MiB while
completed records still borrow owners. Green readbacks and reload of an evicted
red source remain correct. All 88 host tests, Rust release and 1,885 serial
workspace tests pass (38 ignored).

The standalone Orbis probe has no Cordial MCP endpoint. The existing private
file-control runner supplies 10 Hz pointer input; the diagnostic harness
compares 64/128/64/128 within one process and excludes partial/readback
windows. GPU vertex caching and descriptor replacement remain enabled
throughout the comparison. No game/library contents or session data enter Git.


The first game run, run-qodpktwy, crashes entering the world before either
optional cache is enabled, so it supplies no 64/128 comparison. Null PC and
caller 0x203d099e2 match the earlier run-ktbkg0he failure. Core argument registers
are rdi=0x8ca8 (GL_READ_FRAMEBUFFER), rsi=0x8ce0 (GL_COLOR_ATTACHMENT0),
rdx=344, rcx=0, r8=0. These match the public glFramebufferTextureLayer argument
shape; both core and EXT lookups are unavailable in the startup diagnostic.
This is a concrete hypothesis, not proof of the indirect callee. The existing
3D texture allocator works, but framebuffer slicing only implements cube faces.
A correct layer implementation must cover read/draw bindings, rectangular mip
slices, parent synchronization, invalidation and pixel/lifetime tests. Returning
success without those semantics would conceal the missing implementation.
Public API reference: https://wikis.khronos.org/opengl/GLAPI/glFramebufferTextureLayer
Private core stack/register logs remain under build/. No client instructions,
texture contents, credentials or account data are included here. A successful
unchanged retry would not establish that this crash is fixed.


Unchanged retry run-bt15f951 reaches the same world and completes four 45-second
windows, each with 450 pointer events (10 Hz), without readbacks in the accepted
windows. Table values are per-frame wall time; presentation rate uses complete
windows only. The world is live, so background actors and cache contents can
change; draws remain approximately 425-430/frame.

| Capacity/window | Presentations/s | Texture ms | Budget rejects/frame | Rejected MiB/frame | Cached MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| 64 A | 5.329 | 36.318 | 2 | 37.250 | 62.696 |
| 128 A | 7.989 | 6.755 | 0 | 0 | 99.946 |
| 64 B | 5.450 | 38.883 | 6 | 37.335 | 62.611 |
| 128 B | 8.038 | 6.768 | 0 | 0 | 115.947 |

The paired improvement is 49.9% and 47.5%. Larger capacity removes about 37 MiB
of rejected admission attempts per frame and two or more repeated builds.
Uniform work also drops from 46.6 to 13.7 ms/frame, queue-present from 43.9-45.8
to 33.5-33.7 ms, and fence wait from 28.2-28.9 to 16.5-16.7 ms. These secondary
wall-time changes are correlated effects, not separately isolated optimizations.
Cache membership after shrinking differs (2 versus 6 rejected attempts), but
similar rejected bytes and both reversible presentation-rate changes support
the capacity bottleneck. Defaults remain 64 MiB and GPU vertex caching off;
this is not a measurement of either policy in isolation with GPU caching off.

Fresh screenshots after measurement show the same scene, then W movement with
128 MiB enabled and again after restoring 64 MiB/GPU-cache-off. Key release is
acknowledged each time. Exact candidate is build/texture128-client.elf; raw
windows are build/texture128-{64a,128a,64b,128b}.json, aggregate is
build/texture128-summary.json, and private captures are
build/frame-split-texture128-{enabled,enabled-move,restored-move}.png.
No physical PS4 result or new PKG is implied by this emulator comparison.

The retry completes its 480-second observation, activity teardown and guest
finalizers. Runner cleanup terminates the remaining emulator (-15), with
cleanup_complete=true and cleanup_forced=false. No diagnostic emulator from
these runs remains active; the unrelated emulator is untouched.


## Object-name lookup cache (2026-11-06)

The local candidate tested replacing the linear scan of up to 4,096 or
1,024 object records on every lookup. Two 1,024-entry uint16 hint tables
stored slot+1, using 4 KiB total per context. A hint is accepted only when the
current slot still has the requested name and is not deleted. Collisions,
retained deleted objects and reused slots fall back to the authoritative scan.
No object lifetime, GL binding or GPU ownership rules change. Name zero remains
unbound. The profiling marker `/data/cordial-object-lookup-linear` selects the
original scan without reading/updating hints. Cumulative counters report hint
hits and linear object-record probes, separately for buffers and textures.

Native run-ugatn3t9 passes the full Vulkan-validation fixture, including both
policies with colliding names and deleted names retained by VAOs/FBOs. Reusing
a buffer name preserves the old VAO's 16-byte object while resolving the new
48-byte object; red/blue/green readbacks distinguish retained and replacement
textures. Repeated live lookups hit hints only in the enabled policy. No
VUID/threading diagnostics were found. All 88 host tests, Rust release and
1,885 serial workspace tests pass (38 ignored).


Game run-l5_qfixg completes 540 seconds, guest finalizers and emulator exit 0.
Four 45-second/450-event windows with 128 MiB textures and GPU vertex caching
held on give linear/cached/linear/cached rates 7.714/8.014/8.057/7.772 per second.
Draw counts stay about 422-424/frame. Buffer probes fall about 473,000 -> 798,
texture probes about 226,000 -> 1-9, but the FPS result does not repeat. The
candidate is therefore not retained in the shipping source. Its exact ELF,
patch, raw windows and summary remain under build/object-lookup-* for reference.
No new performance improvement is claimed. This also exposes approximately
19,100 timed GL API calls/frame: instrumentation overhead needs its own control
before using the inclusive GL cost as a CPU bottleneck estimate.


## API timer overhead control (2026-11-06)

Profiling can retain GL API call counts while suppressing the per-call start/end
clocks with `/data/cordial-profile-no-api-time`. Records identify `api_timing=0`;
`gl_us=0` then means unmeasured, not zero execution cost. Other scoped phases
remain enabled. Default remains full timing. Native run-egshhidt and all host/
Rust checks pass. Game run-7gi9hky4 completes 540 seconds and normal teardown.
Four timed/counted/timed/counted 45-second, 10 Hz windows give
8.049/7.819/7.837/8.211 presentations/s, with about 19,400-19,600 GL calls/frame.
There is no repeatable large FPS improvement. Keep this control available for
future measurements, but do not call it a rendering optimisation or interpret
its zero GL time as removed work. Raw results are build/api-timing-*.json.

Both controls use the private Orbis file-control runner because the standalone
probe has no Cordial MCP endpoint. No captures/builds overlap accepted windows;
128 MiB textures and GPU vertex caching are held on. Background world actors
and the unrelated emulator remain sources of timing variation.


## Bounded buffer-map staging reuse (2026-11-06)

The old map/unmap path allocated and freed CPU staging for every mapping.
Requests of at least 64 KiB also allocate/map and unmap/release direct memory.
A bounded context-local pool now reuses only idle staging: eight slots, at
most 1 MiB per block and 4 MiB total requested capacity. Allocator headers
and direct-memory page rounding are additional. Active mappings and immutable
GPU snapshots never enter the pool. Best-fit reuse still copies the requested
old bytes; map length, explicit flush bounds and writeback remain unchanged.
Oversized blocks are freed, allocation failure drains the idle pool before one
retry, and context cleanup frees all retained blocks. Profiling can select the
old allocation policy with `/data/cordial-map-staging-transient`. Switching
to it drains only idle blocks. `buffer_map` and `buffer_unmap` timings are
nested inside GL timing, not additive; cumulative allocation/reuse counters
count staging operations, not GPU uploads.

Native run-m65a9f1c passes the full graphics fixture with Vulkan validation.
Both policies cover concurrent non-aliasing maps, retained larger blocks with
short explicit flush ranges, unflushed edit isolation, the idle byte budget,
oversized maps, reinitialization/deletion, immutable GPU snapshots and coloured
readbacks. Direct-memory usage returns to the pre-test baseline after cleanup.
All 88 host CTests, Rust release and 1,885 serial workspace tests pass (38 ignored).
Exact candidate: build/map-staging-client.elf.

Preliminary game run-6cgpu18g completes 600 seconds, activity teardown, guest
finalizers and emulator exit 0 with cleanup. Its first 25-second window overlaps
world loading and is not a valid steady-state baseline. The subsequent short
windows suggest about 259 allocations/frame disappear, and map+unmap falls
from roughly 12.1 to 6.7 ms/frame, but 7.94 versus 8.00 presentations/s does
not establish a substantial FPS gain. Preserve these as preliminary results
under build/map-staging-preliminary-*.json, not the final comparison. Fresh
world and W-input captures show rendering and movement; key release is
acknowledged. Both optional cache markers are removed before teardown.

Steady-state repeat run-2p2jd1rg waits through loading and a 45-second input
warmup, then confirms the world with a fresh capture. Four 45-second windows
with 450 pointer moves each (10 Hz) select transient/retained/transient/retained.
Full API timing, 128 MiB texture cache and GPU packed-vertex cache stay enabled.
The first partial record is excluded, as are mismatched modes and readbacks.
No builds or captures overlap the measured windows.

| Policy | Presentations/s | Map + unmap ms/frame | Allocations/frame | Reuses/frame |
| --- | ---: | ---: | ---: | ---: |
| transient 1 | 8.348 | 11.958 | 256.57 | 0 |
| retained 1 | 8.534 | 7.736 | 1.00 | 255.02 |
| transient 2 | 8.204 | 12.855 | 259.56 | 0 |
| retained 2 | 8.434 | 6.933 | 0.45 | 255.40 |

There are 426-429 draws/frame. Accepted presentations total 630 transient and
660 retained; aggregate rates are 8.279 and 8.484/s, about +2.5%. Weighted map
plus unmap cost falls 12.385 -> 7.335 ms/frame. This is a repeatable reduction
in allocation work and a small scene-specific throughput gain, not a major
FPS breakthrough. Retained requested capacity is 896,000 bytes. Allocation/
reuse rates use differences between cumulative counters and their matching
inter-record frame counts, excluding the first accepted record's frames.

Keep bounded staging reuse enabled by default. The fresh final capture shows
world, avatar and readable UI. The 480-second observation, activity teardown,
guest finalizers and emulator exit 0 complete normally, with cleanup_complete.
Markers are removed, restoring 64 MiB textures/GPU cache off while retaining
the new staging policy. Raw windows and summary: build/map-staging-*.json;
measurement log: build/map-staging-repeat-measure.log. The unrelated emulator
remains untouched. No PKG is rebuilt and physical PS4 performance is untested.

Next profiling candidates are uniform preparation (~13 ms/frame) and the
remaining unmap cost (~5.6 ms/frame), including packed-cache invalidation.
Queue-present costs ~33 ms/frame on this emulator run, but that includes
host presentation scheduling; it is not established as physical PS4 GPU time.


## Skip unrelated packed-vertex invalidations (2026-11-06)

Every buffer write previously scanned up to 512 packed-vertex entries and their
attributes, including uniform-only buffers absent from the cache. Each buffer
object now counts its enabled attribute references in live CPU cache entries.
Insertion increments each referenced attribute, and eviction, invalidation and
clear decrement them. A zero count permits skipping the scan; nonzero counts
still use the original full invalidation, including GPU-token retirement.
The count belongs to the stable object, not its reusable GL name. Multiple
attributes referencing the same object are counted and removed separately.
This adds one unsigned count per buffer and does not retain additional data.

Profiling marker `/data/cordial-pack-invalidation-scan` forces the original
scan while maintaining the same counts. The `pack_invalidation` phase is nested
inside the calling buffer operation; its time must not be added to unmap/GL
time. Cumulative scans/skips distinguish work avoided from cache entries
actually invalidated. Full API timing and retained map staging stay enabled.
The standalone Orbis probe has no Cordial MCP endpoint, so the existing private
file controls supply input and same-process mode changes for measurement.

Native run-51gqvbt0 passes the full Vulkan-validation graphics fixture. Byte
comparisons run with both scan policies and cover subdata/copy/map/explicit
flush, unrelated uniform writes, duplicate attributes, reused names retained
by inactive VAOs, slot/byte eviction and cleanup. All reference counts return
to zero when the cache is cleared. Existing cross-frame GPU tests preserve
queued pixels after mutation. No Vulkan validation/threading errors were found.
All 88 host CTests, Rust release and 1,885 serial workspace tests pass (38 ignored).
The exact candidate is build/invalidation-client.elf.

Game run-egbfd18n reaches the world, then warms both optional caches for
45 seconds before the comparison. Same-process scan/skip/scan/skip windows
last 45 seconds with 450 pointer moves each (10 Hz). 128 MiB textures, GPU
packed caching, retained map staging and full API timing stay enabled.
Partial/mismatched/readback records are excluded; no builds or captures
overlap accepted windows. Draw counts stay at about 424/frame.

| Policy | Presentations/s | Invalidation ms/frame | Unmap ms/frame |
| --- | ---: | ---: | ---: |
| full scan 1 | 8.067 | 5.682 | 6.195 |
| skip unrelated 1 | 8.217 | 1.525 | 2.035 |
| full scan 2 | 8.127 | 5.683 | 6.197 |
| skip unrelated 2 | 8.153 | 1.548 | 2.062 |

Weighted invalidation cost falls 5.682 -> 1.537 ms/frame, with 256 full scans
per frame reduced to about 1-1.1. Weighted unmap cost falls 6.196 -> 2.049 ms.
These timings overlap. Accepted rates aggregate 690 frames at 8.096/s versus
630 at 8.183/s, only +1.1%. The CPU cost reduction repeats clearly; the FPS
difference is small enough that scene/host variation remains material. Keep
the bounded bookkeeping optimisation, but do not advertise a substantial FPS
gain. Cumulative counter differences use inter-record frame counts, excluding
the first accepted record's frames. Raw windows: build/invalidation-{scan1,
skip1,scan2,skip2}.json; aggregate: build/invalidation-summary.json.

Fresh captures show the world/avatar/UI before and after measurement, then W
movement with acknowledged key release after restoring 64 MiB textures/GPU
cache off. Skip-unrelated and retained map staging remain enabled by default.
No new PKG or physical-console result is implied. The unrelated emulator is
untouched. Next investigate texture snapshot lookup: 7.5-7.8 ms/frame here,
with linear persistent-cache and current-frame searches. Uniform timing is
inclusive of texture work; direct uniform upload is only about 2.9-3.0 ms,
not the full 18-19 ms reported by the enclosing uniform phase. Lookup time
partly overlaps texture time, so neither should be summed indiscriminately.

The 600-second observation completes with activity teardown, guest finalizers,
emulator exit 0 and cleanup_complete=true. No diagnostic emulator remains.


## Validated texture snapshot lookup hints (2026-11-06)

Lookup has two ordered searches: 128 persistent owners, followed by each
current-frame snapshot's sampler records. Two 256-entry uint32 index tables
(2 KiB/context) remember recent matches by texture-name bucket. A hint never
owns memory. Bounds and the existing full key are checked before returning:
name, revision, render-target status, min/mag filters and all wrap modes;
deleted sources never match. Collisions, retirement, changed keys and reused
slots fall back to the authoritative search. Persistent owners retain priority
and every persistent hit updates its use epoch. A frame hint is considered
only after the persistent search fails, preserving admission/lifetime rules.

`/data/cordial-texture-lookup-hints` opts into validated hints during profiling.
`/data/cordial-texture-lookup-scan` takes precedence and forces the old searches
without updating hints. Default remains the original scan, because the live
comparison did not improve frame rate. Separate persistent/frame lookup phases
are nested in total texture lookup, which itself overlaps texture/uniform
work. Probe counters count records examined by fallback scans; hint hits are
reported separately. Counters are cumulative and not GPU traffic or uploads.

Native run-jx3s38ny passes Vulkan-validation graphics tests. Lookup fixtures
exercise both policies with colliding names, full-key changes, deleted sources,
invalid indices, retired/reused frame slots and persistent-owner priority.
Both policies also pass GPU pixel checks under cache pressure, 33/66 MiB
working sets, budget shrinking and eviction/reload. The full fixture covers
texture mutation and queued snapshots. All 88 host CTests, Rust release and
1,885 serial workspace tests pass (38 ignored). Exact client candidate is
build/texture-lookup-client.elf. The standalone Orbis probe has no Cordial MCP
endpoint; the existing private file-control runner supplies measurement input
and same-process controls.

Game run-b8yahrvs reaches the world and warms both optional caches before
four 45-second/450-event windows (10 Hz input): scan/hints/scan/hints. Both
optional caches, retained map staging, skip-unrelated invalidation and full API
timing stay enabled. Partial/mismatched/readback windows are excluded; no builds
or captures overlap measurement.

| Policy | Presentations/s | Total lookup ms/frame | Persistent ms | Frame ms |
| --- | ---: | ---: | ---: | ---: |
| scan 1 | 8.412 | 3.651 | 0.661 | 2.688 |
| hints 1 | 8.293 | 1.197 | 0.600 | 0.303 |
| scan 2 | 8.194 | 3.676 | 0.670 | 2.701 |
| hints 2 | 8.013 | 1.287 | 0.652 | 0.310 |

Frame fallback probes fall about 936,000-978,000 -> 55,000-62,000/frame.
Persistent fallback probes stay about 182,000-213,000/frame: misses still
check all 128 owners before using frame hints. Weighted total lookup falls
3.663 -> 1.244 ms/frame, but aggregate presentation rate is 8.307 -> 8.144,
about -2%. Draw counts vary 428-435/frame; other phases also vary. The lookup
cost reduction repeats, but this is not a verified frame-rate improvement.
Keep the candidate opt-in, not enabled by default. The prior run's 7.5-7.8 ms
lookup baseline is not used as this run's control.

Raw windows and summary: build/texture-lookup-{scan1,hint1,scan2,hint2,summary}.json.
Counter rates use differences between cumulative samples and their matching
inter-record frame counts, excluding the first accepted record's frames.
Fresh captures show the world/avatar/UI and W movement with key-release
acknowledgement. The 600-second observation completes activity teardown, guest
finalizers and emulator exit 0 with cleanup_complete. Diagnostic cache markers
are removed. This measured ELF predates the final opt-in default; its algorithm
and both paths are unchanged. No PKG or physical PS4 result is implied.

Final opt-in build passes native run-4rzecquq with Vulkan validation and all
88 host tests. The native fixture asserts scan is the initial default, then
exercises hints throughout the full graphics suite as well as both pressure
policies. Final ELF: build/texture-lookup-opt-in-client.elf. No diagnostic
emulator remains; the unrelated emulator is untouched.


### Presentation boundary follow-up, 2026-11-06

[Correlated CPU/flip/host presentation measurements](PRESENTATION_TIMING.md)
repeat 33.5 ms presentation waiting at about 8.1 FPS. Most of that boundary
is in the host presenter and presentation queue. This adds diagnostic evidence,
not a synchronization optimization or verified FPS improvement.


### GPU-backed host display baseline, 2026-11-06

The [isolated GPU display comparison](GPU_DISPLAY.md) measures 8.269 -> 12.099
presentations/s with 10 Hz input and identical emulator/guest binaries. Host
Vulkan present falls 24.377 -> 0.188 ms/frame. Use the new optional display
wrapper for subsequent performance A/B checks; older Xvfb timings are not its
control. This is a shad test-environment improvement, not a PS4 code change.


### Direct uniform upload follow-up, 2026-11-06

[Two direct-packing experiments](UNIFORM_UPLOAD.md) pass correctness checks but
do not establish a repeated FPS benefit. Candidate source changes are discarded
and baseline artifacts rebuilt. Upload-subphase savings partly move work into
packing. A short GPU-display texture lookup pilot is promising but incomplete;
repeat full same-process windows before changing the opt-in policy.


### GPU-display texture lookup repeat, 2026-11-06

Run-r4o7ki4d, Horse Trials: Eventing, unchanged source at 9113aef. Isolated
GPU display, FIFO, guest vblank 60 Hz, optional 128 MiB texture cache and GPU
packed-vertex cache enabled. Four same-process 45-second windows each deliver
450 pointer events (10 Hz). Camera and avatar stay fixed during measurement.
No builds or requested captures overlap accepted windows. First partial records,
wrong-policy records, readbacks and trace/fence-error records are excluded.
The standalone Orbis probe has no Cordial MCP endpoint; the existing private
file-control harness supplies input and captures.

| Policy | Accepted frames | Presentations/s | Lookup ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: |
| Scan 1 | 510 | 11.751 | 2.310 | 429.92 |
| Hints 1 | 480 | 11.861 | 0.931 | 427.99 |
| Scan 2 | 510 | 12.042 | 2.248 | 430.18 |
| Hints 2 | 450 | 11.926 | 0.913 | 429.93 |

Weighted scan/hints presentation rates are 11.89478/11.89223 per second:
essentially unchanged (-0.02%). Lookup cost drops 2.279 -> 0.922 ms/frame
(-59.6%), but the small FPS increase in pair 1 reverses in pair 2. Keep hints
opt-in. This repeat supersedes the short pilot as the decision evidence;
CPU savings alone do not establish visible frame-rate improvement. The live
world and unrelated host emulator remain sources of noise; these are not
physical PS4 measurements. Packing still costs 10.98-12.11 ms/frame and is
a larger next CPU target.

Raw windows and summary: build/lookup-gpu-horse-{scan1,hint1,scan2,hint2,summary}.json.
Measured baseline ELF: build/orbis-loader-opt/linker/client_probe.elf, SHA256
6aefe990324edf505ea864809292a11460c760338afb3753f959d871be7201b4.
Fresh world and movement captures: build/frame-split-lookup-horse-{ready,movement}.png.
W press and automatic release are acknowledged. No source/default changes,
package rebuild or physical-console result. Temporary cache/policy markers removed.

Two setup attempts are excluded. Run-kmxrqrsc entered LCS: EQuest and failed
before a complete scan window, with hints off: `PS4GL texture record limit`
and `RBXCRASH: OutOfMemoryGraphics (glGenTextures(1, &id))`. This is an open
per-game graphics-capacity issue, not evidence against the lookup algorithm.
Run-fhyn9gue ended on the launcher before measurement (wrapper command exit -2,
compositor exit 0, cleanup complete); its interruption cause is unestablished.
No purchase was made. The correct baseline game is Horse Trials: Eventing;
the earlier conversational reference to Strideway was mistaken.

The measured run completes Activity teardown and guest finalizers; emulator and
compositor both exit 0 with cleanup verified. The unrelated emulator remains
running. Validation this turn is the live A/B, capture/input checks and
`git diff --check`; existing code/tests are unchanged.


### Contiguous vertex-row experiment, 2026-11-06

Candidate against a1cdef5 adds an opt-in bulk copy only when every active
attribute is enabled, non-instanced, exact-width float/32-bit integer, from one
buffer with offsets in reflected shader order and a source stride identical to
the complete output row. Other layouts retain attribute-wise packing. The
unused vertex prefix remains zeroed; cache keys include the policy and toggles
clear the packed cache. No synchronization or snapshot lifetime changes.

Native run-12w699gt passes the full Vulkan-validation suite with the candidate
enabled. Added byte comparisons cover unaligned float/integer rows and rejection
of noncontiguous offsets, defaults, conversion and instance layouts. The first
fixture run, run-97kbrr37, failed because the initial test edit accidentally
extended the sampler loop; that edit was corrected before the complete passing
rerun. All 88 host tests, Rust release and 1,885 serial tests pass (38 ignored).
Logs: build/interleaved-{native2,host-tests,rust-build,rust-tests}.log.

Horse Trials: Eventing run-jskea637 uses the isolated GPU display, FIFO, guest
vblank 60 Hz, both optional caches on and texture lookup hints off. Four
45-second windows each have 450 pointer events (10 Hz); no builds or requested
captures overlap accepted windows. Partial, wrong-policy, readback and timing
error records are excluded. The standalone Orbis probe has no Cordial MCP
endpoint, so the existing private file-control harness supplies input/captures.

| Policy | Frames | Presentations/s | Pack ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: |
| Off 1 | 420 | 10.447 | 13.400 | 430.93 |
| On 1 | 450 | 11.002 | 12.419 | 422.98 |
| Off 2 | 450 | 11.011 | 12.370 | 421.75 |
| On 2 | 450 | 11.002 | 12.307 | 422.88 |

The bulk-copy byte counter remains zero throughout all four windows. There
is no eligible layout in this measured view; the apparent first-pair FPS change
cannot be attributed to bulk copying. The last three windows converge around
11.00/s. Reject the candidate rather than retain an unused path. Restore all
five edited source/fixture files exactly to a1cdef5 and rebuild the baseline
client/native fixture. No production code, default or PKG changes.

Raw data: build/interleaved-{off1,on1,off2,on2,summary}.json.
Local patch: build/interleaved-candidate.patch. Measured ELF:
build/interleaved-candidate-client.elf, SHA256
9a4e52fd7ddbea5faf86460d6dbbe77cc6f82847c32eed30b4d322ad6f51fd18.
World and movement captures: build/frame-split-interleaved-{world,movement}.png;
W and automatic release acknowledged. Diagnostic markers removed. Physical
PS4 performance is untested.

Next: split the existing inclusive pack timer into cache lookup, actual
conversion/packing and cached-payload copying before another algorithm change.
Bulk exact layouts are ruled out only for this view, not every Roblox game.

Restored baseline client SHA256 is unchanged from the previous experiment:
6aefe990324edf505ea864809292a11460c760338afb3753f959d871be7201b4.

The game completes Activity teardown and guest finalizers. Emulator and owned
compositor exit 0, cleanup verified. Other emulator sessions are untouched.


### Detailed packing phases, 2026-11-06

Frame profiling now accepts `/data/cordial-profile-pack-detail` to enable five
additional clock scopes. It is off by default, with no extra clock reads when
disabled. `pack_detail` records the active policy; toggling it resets the interval
and phase counters. Cache contents, ownership and render behavior are unchanged.

- `pack_lookup`: eligibility, initial cache allocation, key construction and CPU
  cache scan/hit bookkeeping. Includes calls rejected as too small to cache.
- `pack_allocate`: miss victim selection/eviction and CPU payload allocation.
- `pack_execute`: actual uncached packing, including prefix clearing, exact
  attribute copies, conversions, constants and instance handling.
- `pack_copy`: copying a cached CPU payload to a new upload slice.
- `pack_bind`: the GPU-cache callback, including lookup, allocation/upload on a
  miss and vertex-buffer binding. It is not a GPU execution-time measurement.

These scopes subdivide inclusive `pack` time. Small bookkeeping and timing
scope overhead remain outside the children; do not add parent and child times.
The native cache fixture checks that lookup/allocate/execute/copy calls appear
only with detailed clocks enabled. Full native Vulkan validation passes in
run-whnr0gha; 88 host tests, Rust release and 1,885 serial tests pass (38 ignored).
Logs: build/pack-detail-{native,host-tests,rust-build,rust-tests}.log.

Game run-wz928jvl, Horse Trials: Eventing, isolated GPU display, FIFO, guest
vblank 60 Hz, both optional caches enabled and texture lookup hints disabled.
Four 45-second windows each deliver 450 pointer events (10 Hz), detail clocks
off/on/off/on in the same process. No builds or requested captures overlap
accepted windows. Partial/wrong-policy/readback/error rows are excluded. A slow
connection warning appeared during loading; its cause was not investigated.
The live world and other host activity limit precision. The standalone Orbis
probe has no Cordial MCP endpoint; its existing private control harness supplies
input and captures.

| Detail clocks | Frames | Presentations/s | Pack ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: |
| Off 1 | 510 | 11.434 | 12.290 | 428.26 |
| On 1 | 480 | 11.456 | 12.070 | 429.12 |
| Off 2 | 480 | 11.414 | 12.253 | 426.70 |
| On 2 | 420 | 11.280 | 11.699 | 428.36 |

| Child phase | On 1 ms/frame | On 2 ms/frame |
| --- | ---: | ---: |
| CPU lookup | 0.392 | 0.389 |
| Allocate/evict | 1.689 | 1.404 |
| Execute packing | 6.100 | 6.125 |
| Cached CPU copy | 0.000 | 0.000 |
| GPU-cache callback | 3.825 | 3.717 |

Both repeats identify actual packing as about half the inclusive cost and the
GPU-cache callback as the next largest component. Cached CPU copying has zero
calls in these accepted windows because reusable data is bound through the GPU
cache. Clock toggles do not show a consistent FPS direction (+0.19%/-1.18%);
this is diagnostic evidence, not a speedup or proof of zero measurement cost.

Next: target actual conversion work or safely reuse retired GPU-cache allocations.
CPU cache lookup is only about 0.39 ms and is a lower priority. The callback
still combines hit lookup with miss allocation/upload; separate those costs if
choosing the GPU allocation route. Never reuse a buffer marked `used` until the
existing completed-command retirement gate releases it.

Raw records: build/pack-detail-{off1,on1,off2,on2,summary}.json. Measured ELF:
build/orbis-loader-opt/linker/client_probe.elf, SHA256
2f516642533a67c0fd67d0cb18b8800eabf4858c81943d6a89db8e80d7c92720.
Fresh world/movement captures: build/frame-split-pack-detail-{world,movement}.png.
W movement and automatic release verified. Temporary detail/cache markers removed.
No package rebuild or physical PS4 performance claim.

Game teardown and guest finalizers complete. Emulator and owned compositor exit
0 with cleanup verified. No unrelated emulator was stopped by this work.


### Reuse completed GPU vertex allocations (opt-in), 2026-11-06

`/data/cordial-gpu-packed-recycle` enables exact-size allocation reuse during
frame profiling. It is off by default and useful only with the optional GPU
packed-vertex cache. Invalid entries retain their buffer/memory allocation;
only entries with `used == 0` may be refilled after the existing completion
gate. Reuse maps/coherently copies/unmaps the same allocation and gives it the
new immutable token. Live entries, mismatched sizes and failed mappings take
the original path. The existing 512-slot/64 MiB budget includes the retained
pool; eviction still selects only completed entries. Disabling reuse drops
completed invalid entries, while full cleanup releases the pool as before.

`gpu_packed_recycle` reports policy and `gpu_packed_reuses` counts successful
refills. `gpu_packed_uploads` still counts all payload uploads, including refills;
subtract reuse deltas to derive fresh-allocation upload counts over matching
intervals. No persistent mappings, fence removal or queued-buffer overwrite.

Native run-cao257xo passes full Vulkan validation, including queued pixel values,
recycling after completion, rejection of still-used and different-size entries,
disabled-pool cleanup and live-entry budget exhaustion. All 88 host tests,
Rust release and 1,885 serial tests pass (38 ignored). Logs:
build/gpu-recycle-{native,host-tests,rust-build,rust-tests}.log.

Horse Trials: Eventing run-cyprhwon uses isolated GPU display, FIFO, guest
vblank 60 Hz, both optional caches on, lookup hints off, detailed pack clocks
on throughout. First four windows use one fixed view, off/on/off/on; each is
45 seconds with 450 pointer events (10 Hz). Because FPS results disagree, an
additional off/on pair follows the movement check in a new fixed view. Compare
pair 3 internally; do not aggregate it with the earlier view. No builds or
requested captures overlap accepted windows. Partial, wrong-policy, readback
and timing-error records are excluded. The standalone Orbis probe has no
Cordial MCP endpoint; existing private file-control input/captures are used.

| Policy | Frames | Presentations/s | Pack ms/frame | GPU-cache ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off 1 | 480 | 11.603 | 8.576 | 1.821 | 428.04 |
| On 1 | 450 | 10.735 | 9.153 | 1.566 | 429.48 |
| Off 2 | 480 | 11.460 | 8.498 | 1.732 | 429.36 |
| On 2 | 450 | 11.647 | 7.671 | 1.005 | 430.20 |
| Off 3, after movement | 510 | 11.860 | 8.602 | 1.806 | 413.29 |
| On 3, after movement | 480 | 11.866 | 7.931 | 1.102 | 410.17 |

Reuse counters increase in all enabled windows (2,325/1,800/1,885 between
accepted endpoints) and remain fixed in disabled windows. No new GPU-cache
fallbacks occur; peak retained GPU cache across accepted records is 57.322 MiB,
below the unchanged 64 MiB cap. Native assertions independently verify that
refill actually uses the completion gate and preserves pixels.

GPU-cache wall time decreases in each pair, by 0.26/0.73/0.70 ms/frame, but FPS
changes -7.48%/+1.63%/+0.05%. Other measured phases also vary, especially in
pair 1. This establishes a repeated component-cost reduction in this run,
not a repeated FPS improvement or a causal explanation of the first slowdown.
Retain as opt-in for further platform tests; do not enable by default. Actual
packing/conversion remains about 5.5-6.1 ms/frame and is the next larger target.

Raw windows: build/gpu-recycle-{off1,on1,off2,on2,off3,on3,summary}.json.
Measured ELF: build/orbis-loader-opt/linker/client_probe.elf, SHA256
ad08b5958a7d1333b87c8303b8ba04749167c7978ec9fca9d2e833a142a674fc.
Fresh captures: build/frame-split-gpu-recycle-{world,movement}.png; W movement
and automatic release verified. Diagnostic/cache markers removed. No PKG
rebuild or physical PS4 performance claim.

Activity teardown and guest finalizers complete; emulator and owned compositor
exit 0 with cleanup verified. Unrelated emulator sessions were not stopped.


### Vertex conversion follow-up, 2026-11-06

[Detailed execute phases and normalized-byte table](VERTEX_CONVERSION.md) identify
generic conversion as the largest execute component. The narrow UNORM8 path
saves 0.18-0.20 ms per frame with bit-identical output; two same-process pairs
improve FPS, weighted +1.45% observed. Enabled by default with a diagnostic
disable marker. The remaining conversion work and prefix zeroing dominate.

## Typed conversion follow-up (2026-11-07)

[Typed attribute dispatch measurements](VERTEX_CONVERSION.md#typed-attribute-dispatch-candidate-2026-11-07)
show 0.886/0.937 ms lower conversion time with mixed overall FPS. The candidate
remains opt-in. Correction: ~17.6-17.8 ms/frame is inclusive uniforms (including
texture work), not uniform upload alone (~3.5 ms). Split its remaining costs.

### GPU-display uniform split and retention recheck, 2026-11-07

[Repeated uniform measurements](UNIFORM_UPLOAD.md#uniform-detail-profiling-2026-11-07)
separate reservation (~1.1 ms) from copying (~1.56 ms). Existing page retention
reduces reservation but increases copy cost to ~8 ms and loses 18-19% FPS in two
same-process pairs on the GPU display. Keep transient pages as default.


## 2026-11-08: larger transient upload pages rejected

> Follow-up: after fixing the stale deferred-flip flag, repeated controls show
> an FPS gain. The opt-in candidate is now retained; see
> [LARGE_UPLOAD_PAGES.md](LARGE_UPLOAD_PAGES.md). The rejection below describes
> the earlier build and synchronous-wait measurements.

With the two-slot pipeline enabled and deferred flips requested, the prior detail profile
showed roughly ten transient upload pages/frame. A local candidate raised the
minimum fresh transient page from 1 MiB to 4 MiB, keeping retention unchanged,
the 256 MiB reservation ceiling and a 1 MiB fallback near that ceiling. The
profiling marker was `cordial-upload-pages-large`; it is not in the final source.

103 host tests and Cargo release/workspace tests passed. Native run-uhstxsgk
passed the extra copy/direct immutable-pixel rounds, then stopped on an old
six-round timing assertion; changing the fixture to derive expectations from
eight rounds corrected that test. Full Vulkan-validation run-elpdyg80 passed,
including explicit 4 MiB page checks, red/green uniform pixels, 255 MiB plus
1 MiB fallback, rejection above the reservation ceiling and complete retirement.
Guest pass, exit zero and runner/display cleanup were verified.

Game run-2nm1a0xq held pipeline, requested deferred flips, asynchronous fences, owned
texture barriers, GPU packed caching, 128 MiB texture cache, sampler variants
and uniform detail on. Four 45-second windows followed 15-second warmups with
10 Hz input; first partial rows excluded, no captures/builds in accepted windows.

| Page policy | Frames | FPS | Creates/frame | Page retirement ms/frame | Uniform reserve ms/frame | Queue present ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 MiB A1 | 840 | 19.702 | 10 | 2.596 | 1.541 | 6.988 |
| 4 MiB B1 | 870 | 19.750 | 3 | 1.326 | 1.251 | 9.002 |
| 1 MiB A2 | 840 | 19.679 | 10 | 2.598 | 1.609 | 6.580 |
| 4 MiB B2 | 870 | 19.824 | 3 | 1.279 | 1.261 | 9.435 |

The paired FPS differences are only about +0.24%/+0.74%. CPU allocation and
retirement savings repeat, but queue-present wall time rises and the overall
frame-time gain is negligible. Do not call this a meaningful FPS improvement.
A later lifecycle audit found the cached deferred flag could remain enabled
after display recreation while the native swapchain reverted to synchronous
mode; these runs contain same-scope flip waits. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md).
This invalidates treating the marker alone as proof of asynchronous presentation. Deferred event
trace counters cannot correlate cross-scope waits. Reserved upload memory rises
from about 10 to 12 MiB. Draw counts are about 433–435/frame in all windows;
there are zero pending guards and no texture-budget rejects. Rendering and W
movement with automatic key release pass. All eight policy markers are removed.

Reject the candidate and restore the c341ae95 implementation, including its
native fixture; do not retain another runtime policy for this negligible gain.
Local evidence: `build/large-pages-*-measure.json`, `build/large-pages-series.log`,
`build/frame-split-large-pages-before.png`, `build/frame-split-large-pages-after.png`,
`build/large-pages-rejected.patch` and `build/large-pages-candidate-*.elf`.
Candidate SHA-256:
- client: `518027d6799a47c5efd69326310f742bcdc83522ad692addc66d18945cbd424b`
- fixture: `895b47dc9978ac22ffbd493aceae8e2a56de690078c646b6bfa5f3a902b8ee38`

The standalone Orbis probe has no MCP endpoint; existing private file controls
supply input and captures. Proprietary inputs/runtime evidence stay local.
30 FPS remains unmet; no package or physical-console test.

The full 600-second observation and teardown completed: guest pass, emulator
exit zero and runner/display cleanup complete. Restored source rebuilds and all
103 restored host tests pass. Only this finding is committed.

A separate post-movement 15-second `cpu-clock:u` sample with 10 Hz input and
the large-page marker OFF collected 2,399 samples, none lost. This is a CPU
profile, not a comparable FPS control or elapsed-time attribution. Local files:
`build/large-pages-perf.data`, `build/large-pages-perf-report.txt`.
Top self samples include RB-tree iteration (4.92%, with map/release callers),
MemoryManager::Free (3.42%), NativeClock::GetTimeUS (2.63%) and SearchFree (1.21%).
Guest stack mapping must subtract the actual 0x400000 eboot load base recorded
in this run's emulator log. Mapping against the saved candidate ELF identifies
`destroy_upload_page` through `vk_ps4_FreeMemory` and a separate
`ps4glBufferFree` path. Initial unadjusted guest addresses are not valid symbols.
This includes user CPU only, excludes kernel fault cost, and has incomplete
guest stacks; do not infer percentage of total frame time from these samples.

NEXT: investigate reuse of completed CPU snapshot-record arrays, separately
from GPU-visible upload pages. `reserve_snapshot` repeatedly grows direct-backed
metadata; retirement currently frees that array every frame. Any pool must
remain bounded, follow each recording owner, clear all texture/descriptor pins
before reuse and release fully on reset/destroy. This is a hypothesis to test,
not an implemented optimization or established gain.


## API clock recheck with combined policies, 2026-11-08

Run `run-gc0ki0zh` uses the unchanged `70e2e604` client ELF (SHA-256
`389a40ec5c78b51db08539f114dd412223f489c2d9a2024306eb76f95ad4346b`).
Native fetch, GPU recycle, snapshot pooling, typed packing, prefix suppression,
4 MiB transient pages, pipeline, effective deferred flips, owned transitions,
128 MiB texture cache, sampler variants and uniform detail remain enabled.
Only `cordial-profile-no-api-time` changes. Full/count-only/full/count-only
windows each last 45 seconds after 15 seconds of 10 Hz pointer warmup, first
partial rows excluded; no builds or captures overlap accepted windows.

| API clocks | Frames | FPS | GL calls/frame |
| --- | ---: | ---: | ---: |
| On A1 | 1170 | 26.658194 | 19866.96 |
| Off B1 | 1200 | 27.297590 | 20095.85 |
| On A2 | 1020 | 23.407421 | 20081.89 |
| Off B2 | 1050 | 23.783503 | 19905.70 |

Count-only gains are +2.40% and +1.61%, not enough to reach approximately
30 FPS. Both modes slow down in the second pair; the cause is not established.
Do not turn the first count-only window into a new stable FPS baseline or
attribute the between-pair decline to the marker. API time is zero by design
when clocks are disabled; API call counts remain active. This is a diagnostic
cost control, not a rendering optimisation. Full timing remains the default.

Rendering and one-second W movement with automatic release pass. Full
480-second observation, guest finalisers/teardown, exit zero and runner/display
cleanup pass; experimental markers are removed. No source or binary changes
were required, so the prior host/native/Rust checks were not rerun for this
configuration-only experiment. Raw data and captures remain local.

## 2026-11-08: CPU packed-storage recycling reaches approximately 30 FPS

See [CPU_PACKED_RECYCLE.md](CPU_PACKED_RECYCLE.md). Default-off exact-size
CPU recycling with oldest-idle replacement retains the existing 64 MiB
live+idle budget. Full off/on/off/on control run-u32rldi_ measures
28.340/29.048/27.979/30.639 FPS (on windows combined 29.850); earlier corrected
run-pypwk7sl completed one 26.981/29.754 pair before normal observation end.
Seven fresh allocations/frame become seven reuses and zero allocations in both
on windows. Rendering/movement, 105 host tests, sanitizers, Cargo and native
Vulkan lifetime/byte/cleanup tests pass. Approximately 30 FPS is scene-specific
shadPS4 evidence, not a locked floor or physical PS4 validation.
