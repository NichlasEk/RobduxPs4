# Deferred VideoOut flip experiment

## Recreated-display correction (2026-11-08)

Joining Horse Trials destroys the EGL backend and creates a new display. The
bridge retained a process-static `deferred_flip=1`, but the replacement swapchain
started with its own flag false. Marker policy compared against the stale bridge
value and skipped the setter. The profile printed that same stale value. This
explains why subsequent CPU savings coexisted with long synchronous flip waits.

An instrumented run, `run-zfh4xj0t`, records `FLIP_INITIAL bridge=0 native=0`
before joining, and `FLIP_INITIAL bridge=1 native=0` after recreation. The log is
reopened on backend start, so only the second header remains in the final file;
the first was observed live. Explicit marker off/on restores the real mode.

The fix removes the duplicate bridge flag. Policy and reporting read the native
swapchain through `cordialSwapchainDeferredFlipState`; unavailable/lost state is
-1, not an enabled mode. Successful backend destruction also clears pipeline
bookkeeping after both owners and the display have been destroyed. Default mode
and pending-flip ownership/drain requirements are unchanged. Removing
`cordial-defer-flip` remains the synchronous rollback.

Same-process off/on/off/on controls in that instrumented run hold native scaled
fetch, allocation recycling, snapshot pooling, frame pipeline, owned texture
transitions, 128 MiB texture cache, sampler variants and uniform detail enabled.
Typed packing and prefix suppression remain off. Each 45-second window follows
15 seconds of 10 Hz pointer warmup; first partial rows are excluded.

| Effective deferred mode | Frames | FPS | QueuePresent ms/frame |
| --- | ---: | ---: | ---: |
| Off | 840 | 19.780086 | 11.126088 |
| On | 1020 | 23.353844 | 0.014732 |
| Off | 840 | 19.316863 | 9.295099 |
| On | 1050 | 24.210799 | 0.013969 |

Both native and bridge telemetry agree in every accepted row. Same-scope flip
wait counters become zero when enabled. Captures outside the accepted windows
show the established stableyard view and forward movement after a one-second W
press/release. These controls prove reactivation's effect, not yet the final
source fix's startup behaviour. This 720-second observation completes with
guest finalisers/teardown, exit zero and runner/display cleanup; experimental
markers are removed.

The final source passes all 104 host tests, Cargo release and serial workspace
tests. Native Vulkan-validation run `run-p97g6s7b` passes the full fixture and
the added destroy/recreate test: mode unavailable after destruction, initially
off on the replacement, re-enabled with two-owner green pixel readback, then
disabled and shut down. Guest pass, exit zero and runner/display cleanup pass.

### Final game build and packing combination

Final run `run-cjktd9z5` automatically logs `DEFERRED_FLIP enabled=1` after
recreating the display. No manual deferred toggle is needed. Effective native
mode remains one and same-scope flip-wait counts remain zero in every accepted
row. The same established stableyard scene is used; do not compare absolute
rates across sessions as if they were one controlled pair.

The two existing opt-ins `cordial-pack-typed` and
`cordial-pack-skip-prefix-zero` toggle together off/on/off/on. Other policies
match the instrumented run. Each measurement is 45 seconds after 15 seconds of
10 Hz pointer warmup; first partial rows excluded. No builds or captures occur
inside accepted windows.

| Packing combination | Frames | FPS | Pack ms/frame | Draw ms/frame |
| --- | ---: | ---: | ---: | ---: |
| Off | 1020 | 23.407310 | 7.433938 | 22.399309 |
| On | 1110 | 25.108813 | 6.514276 | 21.168750 |
| Off | 1020 | 23.593205 | 7.528104 | 22.129550 |
| On | 1110 | 25.149893 | 6.842544 | 21.761823 |

The FPS improvements repeat (+7.27% and +6.60%); this tests the combination,
not each packing option separately. QueuePresent stays 0.0137–0.0147 ms/frame.
Draw count varies from 427.8 to 432.8/frame; zero packed-GPU fallbacks occur.
Peak packed-GPU retention is 63.985 MiB. These remain opt-ins. Rendering and
one-second W movement with automatic release pass in before/after captures.
The approximately 30 FPS goal has not been reached.

The full 480-second observation, guest finalisers/teardown, exit zero and
runner/display cleanup pass; all thirteen experimental markers are removed.
An additional post-movement detail window completes (1260 frames, 28.698 FPS).
That changed view is diagnostic only, not a goal/control result. Pack is
4.405 ms (execute 2.012, exact copy 1.553, float fallback 0.380, prefix zero),
uniforms 7.026 (reserve 0.640, copy 1.217), retirement 4.934 (pages 2.621,
textures 2.115). Nested timing scopes must not be added together.

Final ELF SHA-256 values:

- client: `0d07ffd3df4e0d0e7a65b4de05bd1265e4168e0f507cff9585fa0b44e228353b`
- fixture: `b021c10961bcfb3e8c114d089cde9f29753df94837d5063e951a1d981660bf07`

Earlier snapshot/native-fetch/pack-detail/recycling reports used the stale flag
as evidence of deferred mode. Their raw CPU and FPS comparisons remain results,
but cannot be treated as controls with effective asynchronous presentation
throughout. The relevant documents now explicitly qualify that assumption.


`/data/cordial-defer-flip` selects deferred flip waits in the profiled game
when `cordial-frame-pipeline` is enabled. Default behavior remains synchronous.
Removing the marker drains the outstanding flip before returning to that mode.

The generated swapchain overlay submits the CPU flip and returns CPU image
ownership after acceptance. It retains one pending image/argument, waits for its
event before a subsequent flip and verifies VideoOut status against both fields.
CPU recording may proceed before that event. Immediately before GPU submission,
`cordialSwapchainPrepareRender` drains a pending flip of the image being rendered.
The donor's native safe-render GPU packets remain unchanged. This explicit gate
also covers shadPS4 CPU flips, which do not set the buffer labels used by EOP
flips. It does not infer scanout completion from CPU acceptance alone.

Mode changes, reset, stop and swapchain destruction drain pending flips. Failure
poisons the swapchain and retains unknown ownership instead of pretending the
flip completed. A failed pre-submit drain leaves recording resources detached
until safe quiescence. Donor source and the emulator are unchanged.

The legacy present-trace event counters correlate a submit and wait within the
same QueuePresent scope. Deferred waits occur in a later scope or before GPU
submission, so those event-duration fields are NOT comparable between modes.
Use overall FPS and wall-time scopes; zero event-duration counters in deferred
mode do not mean instantaneous display completion.

## Verification

103 host tests pass, including deferred acquire/submit/drain ordering, mode
changes, flip failure ownership and failed pre-submit resource retirement.
Frame-overlap and swapchain tests pass ASan/UBSan. Cargo release build and
workspace tests pass.

Native `run-yvbh6fxo` passes the full Vulkan-validation fixture, including the
scheduled textured red/blue overlap with deferred flips enabled, disabling the
mode, and shutdown with a queued frame and deferred flip. Guest pass, exit zero,
runner cleanup and isolated-display cleanup are verified.

The standalone Orbis runner has no Cordial MCP endpoint; established private
file controls supply game input/capture. Raw inputs, logs and captures remain
local. This is emulator evidence only; no physical PS4 or new package test.

## Horse Trials comparison

Run `run-n1fckbvo`: same-process off/on/off/on, four 45-second windows after
15-second warmups with 10 Hz pointer input. First partial rows are excluded.
Pipeline, guarded async fences, owned texture transitions, packed GPU cache,
128 MiB texture cache, sampler variants and uniform detail stay enabled.
No capture occurs inside accepted windows.

| Window | Deferred flip | Frames | FPS | Draws/frame | Queue present ms/frame |
| --- | --- | ---: | ---: | ---: | ---: |
| 0 | off | 810 | 19.103 | 437.356 | 6.4584 |
| 1 | on | 960 | 22.116 | 440.344 | 0.0139 |
| 2 | off | 870 | 19.558 | 435.697 | 8.9649 |
| 3 | on | 1020 | 23.049 | 435.627 | 0.0138 |

Paired gains are 15.77% and 17.85%; combined rates are 19.336 off and 22.587 on.
Scene draw counts and contention vary; these are measured emulator results,
not a fixed percentage or console forecast. Both on windows have one async
fence/frame, zero pending guards and no texture-budget rejects. The first on
window has a small number of extra texture builds, with no cache evictions.
QueuePresent wall time drops to about 0.014 ms; the deferred wait can occur
elsewhere, so this does not establish zero total flip wait.

Rendering and W-key movement pass, with automatic release acknowledged.
Local evidence: `build/defer-flip-*-measure.json`, `build/defer-flip-series.log`,
`build/frame-split-defer-flip-before.png` and `build/frame-split-defer-flip-after.png`.

Tested ELF SHA-256:
- client_probe: `5d0d8a401470d0301c6eea9a34f233fac5dbfbabbb64da5f5cdabaf794f130dd`
- integer_vertex_probe: `52f60c96a1795b08802f36d0c9199c04b9f098901ec324fe3c3b0949057b7037`

After the build, changes to source comments and provenance/documentation only
do not alter executable behavior. Removing `cordial-defer-flip` is the runtime
rollback; reverting the scoped commit removes the experiment. It remains opt-in.
30 FPS is still unmet: 22.587 FPS is about 44.27 ms/frame versus 33.33 ms.


## Next bottleneck diagnostic

After movement, a separate 15-second warmup and 45-second pack-detail window
accepted 1,050 frames at 23.896 FPS. This changed viewpoint/detail instrumentation
is not a fifth comparable control. `build/defer-pack-measure.json` identifies
vertex packing 7.500 ms (execute 4.902, including convert 2.781, exact 0.973,
prefix 1.066), binding 1.607, invalidation 1.102; uniforms 8.119 ms
(including upload 3.069, reserve 1.832 and copy 1.196); retirement 5.487 ms
(including upload pages 2.799 and textures 2.178). These are nested scopes.
Investigate conversion/binding and upload reservation next. Historical retained
upload pages severely regressed shadPS4 CPU writes; see UPLOAD_PERFORMANCE.md
before revisiting reuse. All eight measurement/policy markers were removed.

Full 600-second observation and guest teardown complete: guest pass, emulator
exit zero, runner cleanup complete; isolated display command exit zero and
cleanup complete. No physical-console result is implied.
