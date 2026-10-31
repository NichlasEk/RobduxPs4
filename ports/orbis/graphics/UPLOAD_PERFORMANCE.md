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
