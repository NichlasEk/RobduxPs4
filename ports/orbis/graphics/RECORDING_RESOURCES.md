# Recording resource ownership

2026-11-08. This prerequisite moves snapshot records, upload pages and frame
texture-lookup indices into one explicit recording owner. Submission transfers
that bundle out of the GL context into PS4GLFrameOwner. It stays there during
pending waits, timeouts and completed-command replay. Resume and retirement
restore it only after the existing completion gate. Presentation restores it
after completion so profiling and final retirement still see the correct frame.

The transfer clears its source and refuses an occupied destination. It copies
handle metadata, not vertex/texture payloads, and performs no allocation or GPU
wait. Descriptor pools and owned texture handles travel with their snapshots;
page mappings and lookup indices travel with the same bundle. Aggregate upload
allocation accounting remains in the context, preserving the existing budget.

A detached-owner guard rejects context-wide snapshot retirement and program
destruction while resources belong to a submission. A second frame owner cannot
begin against that context while its first owner is detached. This deliberately
preserves serial scheduling until shared dependencies can support overlap.
Failure recovery still requires device idle before restoring and retiring the
submitted resources. A failed idle or occupied restore destination retains them.

## What this does not establish

This is not a two-frame renderer, an FPS optimization by itself, or proof that
retiring completed frame A is safe while B is recording/in flight. Persistent
query flags, framebuffer/target lifetime and the queue epilogue still need
submission-specific ownership. Persistent texture-cache borrowing has since
gained per-recording pins; see TEXTURE_RECORDING_PINS.md. GPU packed-cache usage
has also gained per-recording pins; see PACKED_RECORDING_PINS.md. Context-wide
retirement remains behind the serial gate. A second slot must not bypass
that gate merely because its snapshot pointer is now independent.

## Verification

The actual frame-owner host test covers transferred handles and index metadata,
empty source, timeout retention, idempotent submit, completed replay, resume,
presentation, failed submit/wait/idle cleanup, rejection of another owner and
occupied-destination recovery. Two bundles cannot overwrite one another.
ASan/UBSan with leak checking passes. All 94 host tests pass.

The native fixture checks that pending snapshots/pages have left the context,
that context-wide retirement is rejected, and that the submitted owner retains
the original snapshot count through wait and repeated Finish/Flush. Its existing
GPU pixel, continuation, depth/stencil, upload-pressure, readback and texture
fixtures exercise the real allocation lifetimes. The read-only internal
cordial_gl_frame_resources accessor lets tests inspect the current owner without
moving or mutating resources; it is not registered as a GLES procedure.

Initial run-a2zft6kf stopped at an outdated continuation-test assertion that
looked for a submitted upload page in the context. The test now checks that
page in its actual owner, preserving the subsequent retired-address check.
Corrected run-r6es_r9f passes the full fixture with Vulkan validation and exit
zero. Final run-plprufk9, including the second-owner guard, also passes with
Vulkan validation, exit zero and isolated-display cleanup. Exact ELF SHA256:

- client_probe: 544754b8af3d88e69d32fa75d0f436215c3e8b102f365a3f904928d2a5959943
- integer_vertex_probe: ae74c4ef8acaedaa8cdcd99b55ba080ba442ecb712c8713145a3115071c22f42

The emulator remains shadps4-buffer-fault-wide, SHA256
d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476.

Game run-nt3854sc verifies Horse Trials rendering and forward movement with
acknowledged automatic key release. At 1280x720 FIFO/60 Hz with optional GPU
packed cache and 128 MiB texture cache, a 45-second world warmup precedes a
45-second measurement with 450 pointer inputs at 10 Hz. The 20 accepted complete
windows contain 600 frames in 42.884127 seconds: 13.991 FPS, 436.38 draws/frame.
Draw preparation is 30.54 ms/frame (packing 9.10 and uniforms 12.65 nested),
GPU wait 16.69 ms, queue presentation 7.49 ms and retirement 4.35 ms. This is a
single regression window, not an off/on comparison or evidence of a speedup;
spawn position and draw count differ from the preceding run. Temporary markers
are removed after the movement capture. Full observation, activity teardown
and guest finalizers complete with emulator exit zero and runner/display cleanup.

Only client_probe and integer_vertex_probe native targets are claimed built.
The donor sources/archive and emulator are unchanged. Standalone Orbis has no
Cordial MCP endpoint; game verification uses the existing private file-control
runner. Game assets, session state, raw logs and captures remain local/ignored.
No physical PS4 test or new PKG. The 30 FPS mission remains active.

Rollback: commit 0833b3e retains the previous serial frame implementation and
the verified swapchain/fence fixes. Revert this whole resource-transfer change
together; do not mix old context field users with the new bundle layout.
