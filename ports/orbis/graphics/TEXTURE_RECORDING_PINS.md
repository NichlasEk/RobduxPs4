# Persistent texture-cache references per recording

2026-11-08. Borrowing a persistent texture-cache entry pins its slot once per
recording. The recording's 128-bit pin set moves with snapshots and upload pages
into the submitted owner. A frame-local borrowed copy retains the same owner;
it does not acquire an additional reference. Full lookup keys remain unchanged.

Completion drops only that recording's references before cache retirement.
Stale-entry cleanup, full cleanup, budget trimming and admission eviction all
skip referenced slots. Referenced bytes cannot be counted as reclaimable during
admission preflight. Shrinking a budget may defer reclamation while live owners
still hold the excess; new cache admission refuses the over-budget state.
The final owner releases the pin before ordinary cleanup resumes. A pin-only
recording cannot be overwritten by the resource-transfer helper.

Persistent slots are identified by a bounded address-range/alignment check in
the borrow path. Frame-local snapshot pointers are outside that array. No extra
full-cache scan is added to the draw path. GPU handles and cache entries are not
moved while pinned, so slot indices remain stable until the last owner finishes.

This does not enable overlapping frames or establish an FPS gain. Frame-local
texture owners still belong to their snapshot bundle. Render-target views,
query state and queue/presentation resources need their own lifetime handling;
the serial detached-owner guard remains active.

## Verification

96 host tests pass. texture_recording_test exercises the actual borrow,
completion, stale/full retirement, admission and trim policy with a simulated
snapshot destructor. It checks repeated and frame-local borrows, two owners in
both completion orders, repeated completion, bitset boundaries through slot
127, pin-only transfer rejection, source revision changes, admission pressure
and budget shrink with live references. ASan/UBSan with leak checking passes.
The frame-owner test also follows the last-word texture pin through submission,
timeout and restoration.

The native pressure fixture checks that the warmed 33-texture working set has
33 recording pins, that Finish moves them to the submitted owner, and that
presentation clears all references. Existing pixel checks still cover 33 MiB
and 66 MiB working sets, cache-budget shrink, eviction and source reload.
Native run-j01cg8i3 passes those pin checks and the full graphics fixture with
Vulkan validation, emulator exit zero and runner/display cleanup.
The first game run, run-bksan5a6, completes observation/teardown/finalizers and
exits zero, but its last measurement command outlives the configured observation.
That incomplete window is excluded. The same ELF is then run with a 600-second
observation, allowing a complete warmup, measurement and movement check.

Final game run-bmkn9g_r reaches Horse Trials with 1280x720 FIFO/60 Hz, optional
GPU packed cache and 128 MiB textures. A 45-second world warmup precedes a
45-second window with 450 pointer inputs at 10 Hz. Its 18 complete intervals
contain 540 frames in 42.284724 s: 12.771 FPS, 435.73 draws/frame. Draw work is
32.59 ms/frame, packing 11.57 ms and uniforms 10.82 ms nested within it; GPU
wait is 17.48 ms, queue presentation 8.45 ms and retirement 4.42 ms. This single
regression window does not establish a gain or regression against other runs.

A separate subsequent 45-second pack-detail window has 19 complete intervals
(570 frames). Its nested pack timings are lookup 0.436, allocation 1.203,
execution 6.144 and binding 3.245 ms/frame. Execution contains prefix zeroing
1.436, exact copies 1.200 and conversion 3.406 ms/frame. The skipped-prefix packing counter is about
3,044,758 bytes/frame and normalized-byte conversion 140,453 bytes/frame
(endpoint deltas of cumulative counters); the prefix is still zero-filled. Do not add parent/child timings or compare this
instrumented window's FPS as an optimization result. It identifies remaining
CPU work to investigate alongside overlap.

Captures verify rendering and forward movement after a one-second W input;
automatic release is acknowledged. Temporary cache/detail markers are removed.
The full observation, activity teardown and guest finalizers complete with
emulator exit zero and runner/display cleanup.

Exact ELF SHA256:

- client_probe: da11b4720cc8ea9cd3ce5ea24fe44d4130262310cd23ed22048c6ad62bccb7e5
- integer_vertex_probe: c861f99bc5c0ae727ecf9797cc506f9f9e7f922769af8644b952aae1e8cb6378

Only these two native targets are claimed built. Donor sources and the emulator
are unchanged. Standalone Orbis has no Cordial MCP endpoint, so the existing
private file-control runner drives game input/captures. Session state, assets
and raw evidence remain local/ignored. No physical PS4 test or new PKG.
Rollback: 549ce67 retains the prior serial implementation with packed-cache pins.
Do not restore its unpinned texture eviction after enabling frame overlap.
