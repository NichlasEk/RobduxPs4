# Two frame owners and fence-owned completion packets

The internal PS4GLFrameOwner experiment can hold two independently submitted
recordings. allow_overlap defaults to zero. With it enabled, a second owner may
begin while another is detached; the context counts detached owners instead of
using a boolean. Completion remains per fence and serial. Retirement operates
on that owner's bundle, never replacing an active recording. Retained upload
pages stay with the slot and reattach when it begins again. Final destruction
discards retained pages. The context/device must outlive both owners.

Active queries reject an experimental submit/new frame boundary. Timeout retains
ownership. Failed device-idle cleanup retains both bundles and can be retried.
The legacy serial path and its global retirement guards remain the default.

## Fence packets

The previous queue backend reused one device epilogue buffer for fence signaling.
B could overwrite the EOP packet still needed by A. The pinned Cordial queue/sync
source overlays reserve 512 bytes in each sync label allocation, with the first
word as the label and a 256-byte packet region at offset 256. A fence's packet
stays immutable until that fence completes. Reset changes the label, not the
packet. Failed EOP submission returns DEVICE_LOST and leaves the fence unsignaled;
it no longer fabricates CPU completion for that failure.

The donor checkout is unchanged. The generated archive now replaces queue code
alongside the existing command/pipeline/swapchain/sync overlays. General semaphore
wait/signal packets still use donor scratch; this experiment only covers the
semaphore-free queue submissions used by this GL renderer. Queue/device idle is
blocking and must remain serialized on the context owner thread. This is not a
general thread-safe or semaphore-safe Vulkan queue implementation.

## Tests

101 host tests pass. frame_overlap_test links the production frame state machine:
A pending while B records; A retirement leaves B byte-identical; retained pages
return to the correct slot; two pending fences resolve independently, including
reverse completion; active queries reject boundaries; failed idle retains both
owners until a successful retry. queue_packet_test links the generated queue/sync
code and captures submitted addresses: A/B packets occupy distinct allocations,
B/reset cannot change A's bytes, device scratch is untouched, and failed fence
signaling does not claim completion. Both tests pass ASan/UBSan. Cargo release build and workspace tests pass. The existing
production-linked resource retirement test covers the actual destructors/caches.

Native final run `build/orbis-loader-opt/emulator-runs/run-i7dxn6qv` passes the full
integer fixture with Vulkan validation, exit 0 and runner/display cleanup. The
internal cordial_gl_overlap_probe queues two real draw recordings before waiting
on either rendering submission fence. It verifies distinct images, upload buffers
and descriptor pools: images=0,1; detached=2; snapshots=2,2; pages=1,1. GPU readback
returns A=(255,0,0,255), B=(0,0,255,255). Both present and retire; the second owner
is destroyed and the first returns to serial mode with its retained pages.
Earlier clear-only run-69vza1s3 and draw run-785z5i80 passed; the final run adds
explicit cross-owner buffer/pool non-alias assertions and failure cleanup.

This proves native two-owner submission and resources/pixels, not a measured
CPU/GPU time overlap or game speedup. Roblox's bridge still uses its original
single owner. No overlap marker is enabled for game runs by this commit.

Game regression run-y82cx48f renders Horse Trials and passes W-key movement
with automatic release acknowledged. A 45-second warmed window at 10 Hz input
contains 600 accepted frames: 13.803 FPS, 425.700 draws/frame. Draw 30.273 ms,
packing 11.798 ms, uniforms 8.747 ms, textures 3.630 ms, fence wait 15.468 ms,
present 12.092 ms, retirement 3.998 ms per frame. Child costs are nested; do not
add them to the draw parent. The view differs slightly from the prior run and
this is a single regression window, not an attributed gain. Volume slice-major
is default-on; packed-cache, 128 MiB texture cache and sampler variants are on
for the measurement. All four diagnostic/policy markers are removed afterwards.
Full observation, activity teardown and finalizers complete; guest pass, exit zero
and runner/display cleanup are confirmed without forced cleanup.
The first run-ksgqdui_ only reached the detail page before its observation ended;
it exits cleanly but supplies no accepted game-world FPS window.

Final ELF SHA-256:
- client_probe: `284e71fcd8e9c34398add728a6b305192d443620990147dd800c9be8d24f0f1b`
- integer_vertex_probe: `2a1198ec51346eacaf7b44804b237a39fec2cad1ca38c7edbe769c600fe2bcd3`

The standalone Orbis probe lacks a Cordial MCP endpoint. Existing private file
controls drive game input/capture; proprietary data and raw runtime files stay
local. Rollback is a scoped revert, including the paired queue/sync overlay.

## Remaining integration

Use two bridge slots behind an opt-in switch, enqueue current work before
presenting the previous image, and retain native safe-render waits. Preserve a
bridge-wide presentation count and monotonic GL sync serials (or an explicit
owner/serial mapping). Drain all earlier submissions for finish/readback; update
query completion for each owner. Stop/reset must retire both owners before the
context is cleared, including idle slots with retained pages.

OWNED_TEXTURE_TRANSITIONS.md now documents the opt-in draw-owned barriers and
native two-owner textured readbacks. The default and active-query fallback still
submit/wait on the same queue; the game integration must select the owned path
and account for the fallback. Close per-recording profile counters at submission,
not when an unrelated owner retires. Then measure repeated warmed off/on controls
in Horse Trials; only those controls can establish a speedup toward 30 FPS.
