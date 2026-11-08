# Deferred VideoOut flip experiment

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
