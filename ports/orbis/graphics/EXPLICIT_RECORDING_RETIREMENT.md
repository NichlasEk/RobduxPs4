# Retire a completed bundle without replacing the active recording

ps4glRetireRecordingResources(ctx, resources) receives the exact completed
resource bundle. It releases that bundle's packed/texture/target/query pins,
descriptors, snapshots and upload pages. Reusable pages stay in that bundle;
allocation accounting remains context-wide. It never swaps ctx->recording or
resets the active recording's upload counters, texture counters or allocation
failure state. Descriptor pools admitted to the cache are completed; checked-out
pools remain owned by their recording. Shared native storage stays pinned.

The caller must establish completion and reset/discard the bundle's command
buffer before calling. This function is single-threaded retirement, not a fence
wait or permission to retire a pending submission. It does not adjust frame-owner
registration. Direct retirement of the active context bundle is rejected when
a command or detached owner exists. ps4glReleaseVertexSnapshots remains the
serial wrapper, retaining its guards and closing the frame profiling counters.

Upload-page destruction/retention and query release now accept explicit bundles.
Query-pool destruction is separate from begin/end recording, so the retirement
path does not depend on allocation/command-generation branches. The existing
frame owner still schedules serially; a second slot is not enabled by this change.

## Verification

99 host tests pass. recording_retirement_test links the production ps4gl-vulkan.c,
mocking driver destruction only. It retires A while B is actively recording and
checks B's complete resource bundle byte-for-byte. Descriptor pools, owned
textures, retained/transient pages, shared packed/texture caches, color/depth/pair
targets and separate query pools are included. A's stale shared resources survive
until B retires; active counters/failure state remain intact. A second retirement
reclaims retained pages when requested. The serial wrapper rejects premature
retirement and then releases B and resets its counters. ASan/UBSan also pass.

Native run `build/orbis-loader-opt/emulator-runs/run-ufbu5gq2` passes the full
integer fixture with Vulkan validation, emulator exit 0 and runner/display cleanup.
Display result: `build/explicit-retire-native-display/result.json`. This verifies
the production serial wrapper with real GPU pixels/lifetimes; the two-bundle
isolation evidence is the production-code host test, not concurrent GPU execution.

Tested ELF SHA-256:
- client_probe: `5e326f1c00fdaef2a0c0f1d7fd08161b8c5d1590f92a94d8338488258a379e19`
- integer_vertex_probe: `2ac8fa8bb272cbc4a81eb199c8ce22f2e56d3e1d14eff1ec198ccec9372eb0f9`

The isolated hardware display recovered after the earlier GL_OUT_OF_MEMORY
failures; `build/explicit-retire-display-check/result.json` confirms hardware
acceleration and cleanup without starting a guest. No unrelated GPU jobs were
stopped. The standalone Orbis probe has no Cordial MCP endpoint; the existing
private file-control harness supplies game input/capture. Raw inputs stay local.

## Next overlap work

Wire two frame owners to explicit bundle retirement/reattachment while preserving
submission serials, acquired-image ownership, query boundaries and synchronous
readback drains. Retained upload pages should stay with their frame slot rather
than being copied into another live recording. Keep destruction gated on all
owners. Published pipeline handles already remain stable until context teardown.

ps4glTransitionTexture currently submits and waits on the same queue for every
new image. With A pending and B recording, this can drain A and erase the intended
overlap; the serial texture-wait timing does not predict its pipelined cost.
Integrate a correctly ordered image barrier outside the render pass into owned
recording commands, with explicit handling of active queries and failed uploads.
Also give the donor queue epilogue submission-owned storage and defer presentation
without releasing a displayed image early. Preserve the native safe-render wait.

No FPS improvement or physical PS4 result is claimed by this ownership change.
Rollback is a scoped revert; existing packing/performance switches are unaffected.

The current bridge stores submission serials and profiling frame numbers in one
PS4GLFrameOwner. The two-slot experiment must keep a monotonic bridge-wide serial
for GL sync tokens (or map tokens to an owner/serial pair), and a bridge-wide
presentation count for timing windows. Reusing per-slot serials would make old
GL tokens ambiguous. Preserve synchronous finish/readback by draining all earlier
submissions; do not merely point those callbacks at whichever slot is active.

## Game regression

Run `build/orbis-loader-opt/emulator-runs/run-96pzyhem` reaches Horse Trials on
the final ELF, including the preceding query-ownership change. After menu/world
warmup, a 45-second 10 Hz input window accepts 630 frames at 14.258 FPS with
421.660 draws/frame. Volume slice-major stays on; GPU packed cache, 128-slot
texture cache, uniform detail and sampler variants match prior controls.

Per-frame timing: draw 27.290 ms, packing 8.715 ms, uniforms 8.409 ms,
texture 3.688 ms, fence wait 16.224 ms, present 11.521 ms, retirement 3.955 ms.
One texture upload/frame, no eviction/budget/slot rejects. Timings are nested.
The spawn view is slightly farther forward and has fewer draws than the prior
432.903-draw window. This is a rendering/regression observation, not an off/on
comparison or a speedup claim. The 30 FPS gate remains unmet.

Rendering and W-key movement are visually verified; automatic key release is
acknowledged and all temporary markers are removed. Raw measurement:
`build/explicit-retire-world-measure.json`; local images:
`build/frame-split-explicit-retire-before.png` and
`build/frame-split-explicit-retire-after.png`.

Full 360-second observation and process finalizers complete normally: guest pass,
emulator exit 0, runner cleanup and isolated-display cleanup are confirmed in
run results and `build/explicit-retire-game-display/result.json`. No physical PS4.
