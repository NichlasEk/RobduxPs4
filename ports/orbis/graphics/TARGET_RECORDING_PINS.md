# Render-target ownership per recording

Color targets (128 slots), independent depth stores (64) and paired attachment
framebuffers (64) now have context reference counts and per-recording bitsets.
Repeated use by the same recording adds one reference. Moving the recording
bundle transfers those bits; pin-only destinations also reject overwrite.
Completion releases only the specified bundle. Collection still respects live
GL objects and additionally retains every pinned native generation, including
when full collection removes the GL references. Attachment framebuffers are
retired before the image views/images they depend on.

Pins cover target layout barriers, copy/blit sources and destinations, sampled
render-target views (including frame-local cache hits), and both images of a
paired framebuffer. A target's private depth/stencil image shares its color
slot's lifetime. Default swapchain images retain their existing frame ownership.
Creation performs fallible allocation/upload preparation before committing a
color slot, then pins it before the first command. Independent depth creation
likewise commits and pins before its initial barrier: later attachment creation
failure cannot make an already recorded image disposable.

This is a prerequisite for overlap, not an FPS optimization by itself. The
single-frame/detached-owner guards remain. It does not prove concurrent image
hazard ordering or concurrent readback. Before enabling another recording,
queries need owner-scoped completion/release, program/pipeline mutation and
synchronous readback need quiescence across owners, and the donor queue epilogue
and deferred presentation need independently retained ownership.

The next query audit has the same partial-recording edge: query reset is recorded
before prepare_render_target can fail, while the current GL recorded flag is
set only after success. Pin the pool before reset as well as begin/end; release
and resolve only the completing owner's query set. Merely restricting deletion
after a successful begin would miss this case.

## Verification

97 host tests pass. target_recording_test includes the production allocation,
barrier and collector functions with deterministic Vulkan mocks. It checks
shared owners in both completion orders, deduplication, removed GL references,
full collection, framebuffer-before-image ordering, pre-command ownership,
late framebuffer failure, upload failure, private depth import, word boundaries
and transfer refusal for occupied destinations. It also passes ASan/UBSan.
frame_submission_test verifies that all three bitsets move out of the context
at submission and reach retirement intact; the owner suite also exercises
timeout, replay and failure cleanup. The native fixture checks 40 independent
render-target pixels and color/depth/attachment pin transfer at real submission,
with release after presentation.

An initial native fixture called backend glReadPixels directly, bypassing the
bridge's synchronous submission. It failed its new pixel assertion (run-aurrq0f6).
The fixture now uses cordial_gl_proc("glReadPixels"), matching existing fixtures
and the actual client path. No renderer workaround was introduced for that test.

The standalone Orbis probe has no Cordial MCP endpoint; the established private
file-control harness supplies game input and captures. Raw runtime evidence and
proprietary inputs remain ignored/local. No new PKG or physical PS4 test.

Native final run: `build/orbis-loader-opt/emulator-runs/run-kv2ti8ae`.
The complete integer fixture passes with Vulkan validation enabled, emulator
exit 0 and runner/display cleanup complete. Display result:
`build/target-pins-native-final-display/result.json`.

Tested ELF SHA-256:
- client_probe: `6abe3a0ecb355ff18d1d61a8a9b0ebbdf6cc867a68ea2c2a98579aec101d3af0`
- integer_vertex_probe: `6e6b57a004fa58f38d99c960792760bea4b7b7abc605a20ff63f254d7d31c074`

The unchanged shadPS4 executable SHA-256 is
`d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476`.
Rollback is a scoped revert of the target-recording commit; volume packing and
its existing private rollback switch are independent.

Game regression run: `build/orbis-loader-opt/emulator-runs/run-2xrruhpe`.
After menu/world warmup, the 45-second 10 Hz input window accepted 600 frames:
14.046 presentations/s, 432.903 draws/frame, draw 30.724 ms, vertex packing
11.871 ms, uniforms 8.848 ms, texture 3.734 ms, fence wait 15.199 ms,
present 11.766 ms and retirement 4.011 ms/frame. Nested timings are not additive.
Volume slice-major stayed on; GPU packed cache, 128-slot texture cache, uniform
detail and sampler variants matched previous scene controls. One changing texture
upload/frame and no eviction/budget/slot rejects. This is a single regression
observation, not an off/on comparison or an attributed FPS improvement.

World rendering and W-key movement are visually verified; automatic key release
was acknowledged. All four temporary markers were removed after capture.
Raw measurement: `build/target-pins-world-measure.json`; local screenshots:
`build/frame-split-target-pins-before.png` and `build/frame-split-target-pins-after.png`.

The full 480-second game observation, activity teardown and process finalizers
complete normally. Guest pass, emulator exit 0, runner cleanup and isolated
display cleanup are confirmed in the run results and
`build/target-pins-game-display/result.json`. The 30 FPS gate remains unmet.
