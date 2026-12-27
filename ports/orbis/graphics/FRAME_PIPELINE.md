# Opt-in two-slot game bridge

In the 1.17 test launcher, Fast+ enables two frame owners in games with
guarded GL dispatch. Standard and Fast use one. The separate developer
profiler uses its own `/data/cordial-frame-pipeline` switch. See the
[launcher controls](../package/README.md#in-game-frame-timing-117-test-build)
for normal runtime measurement.

Each completed engine frame is enqueued before
the older image is presented, then recording switches to the freed slot. The
first swap queues one image; an empty subsequent swap flushes the last queued
image. Native swapchain acquisition/safe-render waits remain intact.

The pipeline owns image order, frame counts and GL submission serials. The
present counter is the sum of both slot counters; it never jumps backwards on
slot changes. Each slot's new submission maps to a monotonically increasing
bridge serial. Completion advances only past submissions that have actually
completed. Waiting an older fence does not accidentally wait a newly reused
slot, and a timeout keeps pending owners intact. A finite wait shares its time
budget across both slots.

Finish, unbinding and readback complete earlier submissions without presenting
them. Frame readback selects the queued image if the new recording slot is idle.
Mode changes drain and present in order. Disabling moves the current slot's
retained pages back to the legacy recording and discards the other slot's idle
pages. Reset while enabled drains both images before clearing the context;
shutdown drains both and destroys both owners. Parent objects outlive both slots.
Active queries reject an experimental submission boundary; no completion is
fabricated and no slot is advanced after that rejection.

Texture upload/sample counters close when the current recording is submitted,
not when an unrelated older image retires. The existing 30-presentation timing
windows aggregate all bridge work and use the global presentation count. As
before, partial first windows are excluded from comparisons.

The pipeline selects draw-owned texture barriers automatically. During profiled
wrapped game runs it also selects the existing asynchronous fence path, subject
to the existing no-raw-procedure guard. This matters because Roblox normally
creates one fence per frame; a synchronous fence would drain the queue before
the swap. The game's explicit fence waits still wait for their submission. The
current-slot pending guard remains for other traced GL calls; if the engine
mutates state before swapping, it can still introduce a blocking wait. Active
queries retain the texture uploader's synchronous fallback. These limitations
must be measured, not hidden by the scheduler's enqueue order.

## Verification

103 host tests pass. pipeline_order_test exercises the production pipeline
header with controlled owner completions: enqueue B before presenting A; global
fence identity across slot reuse; earlier wait leaves B pending; timeout retains
both pending owners; ordered drain; empty swaps; active-query rejection; and
submission-time counter harvesting. It also passes ASan/UBSan. Existing frame
and resource tests cover actual per-recording ownership/destruction.

Native run-hoit_8s0 passes the full Vulkan-validation fixture with scheduled
red/blue textured images, global fence callbacks, an old fence after slot reuse,
queued-image readback and disable drain. Run-vgy6fjpp additionally tests empty
mode toggles, reset with a queued image, resumed rendering and shutdown with a
queued image. Both guest passes, exit zero and runner/display cleanup complete.
The final profiling policy change selects asynchronous fences automatically only
inside the profiled game path; the game run checks that policy separately.

The standalone Orbis fixture has no Cordial MCP endpoint. Existing private file
controls provide game input/capture; proprietary inputs and raw runtime files
stay local. No physical PS4 or new PKG test is implied. Reverting the scoped
commit restores the old bridge; removing the marker drains to the serial mode.

Game candidate ELF SHA-256 (after automatic profiled async-fence selection):
- client_probe: `d57a0d9ada61eb9da8c593d5f236091c1659d400b0928690036a516bfe7a39f0`
- integer_vertex_probe: `07b5e0069611e9a85b3e5594ac71204f2b767cce016dbd72f83c760dfb59beb4`

Cargo release build and workspace tests pass. Subsequent frame-header comments
only clarify ownership; they do not change executable behavior.

## Horse Trials controls

Run-cj2tzeug: four 45-second windows, each following 15 seconds of warming,
10 Hz pointer input, first partial timing rows excluded. Owned texture barriers,
packed GPU cache, 128 MiB texture cache, sampler variants and volume slice-major
stay enabled in both modes. No capture occurs inside an accepted window.

| Window | Pipeline / async fences | Frames | FPS | Draws/frame | Fence wait ms/frame |
| --- | --- | ---: | ---: | ---: | ---: |
| 0 | off | 570 | 13.475 | 422.602 | 16.4918 |
| 1 | on | 780 | 18.097 | 423.126 | 0.0007 |
| 2 | off | 540 | 12.731 | 427.463 | 17.0610 |
| 3 | on | 780 | 18.076 | 441.427 | 0.0007 |

Paired changes are +34.30% and +41.99%. Combined rates are 13.102 off and
18.086 on. Draw counts/content and contention vary, so the precise percentage
is scene/run-specific. Both on windows use one asynchronous fence per frame
and zero pending guards. The mechanism result is removal of the synchronous
fence wait while the second recording is prepared. The final on window has
about 1.019 texture builds/barriers per frame and a few cache evictions; no
texture budget rejects occur. Rendering and W-key movement pass, with automatic
release acknowledged. All six policy/diagnostic markers are removed afterwards.
Full 600-second observation, activity teardown and finalizers complete: guest
pass, exit zero, no forced cleanup and runner/display cleanup confirmed.

Local evidence: `build/pipeline-*-measure.json`, `build/pipeline-series.log`,
`build/frame-split-pipeline-before.png` and `build/frame-split-pipeline-after.png`.
The marker remains opt-in; removing it drains back to serial behavior.

## Remaining frame budget

The first on window is about 55.26 ms/frame, still about 21.93 ms above the
33.33 ms target. Draw is 29.208 ms (including pack 11.190 and uniforms 8.644).
Present is 12.385 ms, including queue present 8.306 and retirement 4.079;
queue present is mostly flip-event wait (8.287 ms). Do not add these nested
parent and child measurements. Upload-page retirement accounts for 2.603 ms,
and uniform upload for 2.967 ms. The game still uses transient upload pages;
`cordial-upload-pages-retain` is a separate historical experiment with caveats
in UPLOAD_PERFORMANCE.md. Revalidate those caveats before enabling reuse.
Next candidates are flip-wait scheduling and CPU upload/vertex preparation;
no arithmetic subtraction alone establishes an achievable FPS or hardware result.
