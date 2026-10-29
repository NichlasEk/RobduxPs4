# Bounded native framebuffer colour blit

A normal-settings client test (run-pb61iyai) opened Steal An Egg and failed on
its render thread at PC0. The GL lookup log reports glBlitFramebuffer and its EXT
alias unavailable; preceding READ/DRAW_FRAMEBUFFER binds produce INVALID_ENUM.
A read-only symbolic core unwind and the public ABI argument registers match
(0,0,383,216,0,0,383,216,COLOR_BUFFER_BIT,NEAREST). No client disassembly or patch.
This is distinct from the existing Worker B PC0x20371e503/read0x11600 fault.

Implemented subset: separate READ/DRAW bindings (FRAMEBUFFER binds both), binding
queries and deletion, read-source selection for ReadPixels and CopyTex, and
forward, equal-size colour blits between matching formats. Rectangles clip to
source/destination bounds and the destination scissor. Default-image Y orientation
is converted to/from the offscreen GL row order. NEAREST and LINEAR coincide for
this equal-size case. Scaling, reversal, depth/stencil, format conversion and
same-image blits return explicit errors. This does not establish GLES3 conformance.
Existing attachment-target and default ReadPixels limitations remain.

Transfers use image-to-buffer detiling followed by buffer-to-image tiling, because
the native Vulkan driver does not implement vkCmdBlitImage. The donor archive and
sources remain unchanged; prepare-vertex-driver.py adapts the hash-pinned source.
Upload now preserves a whole destination tiled surface in GPU scratch, applies
regions there, then publishes the complete backing surface. It also handles the
VideoOut-owned destination allocation; swapchain usage includes TRANSFER_DST.
The scratch slots follow the driver's existing recording/fence lifetime.

## Verification

Direct partial destination writes failed run-zhh9v2jm, run-3wdboga2 and
run-edi9v3hh: copied pixels remained blue. Completing previous commands first
(run-hvwq0cm_) did not fix it and that experiment was removed. The source readback
in run-d7i1io5k was correct while the destination remained unchanged.

With whole-destination scratch publication, run-1_i51i2_ passed the complete
integer_vertex_probe. Extended fixture run-dy1qj1vs also passed, including:

- Every pixel of an offscreen copy with destination scissor and unchanged borders.
- Every display pixel after an FBO-to-display copy, checking top/bottom orientation.
- Display-to-FBO copy with negative destination clipping.
- Separate read/draw binding queries, CopyTex source selection, deletion reset.
- Explicit errors for unsupported scaling and depth copying.
- Existing gradient/mip-bias, shader output, texture, vertex and buffer regression tests.

Final checkpoint run-d46mfrcx repeats the full native suite PASS after binding
cleanup and diagnostic integration. All84 host tests pass (build/blit-host-tests.log). Emulator pass is not physical
PS4 proof. Native suite termination by runner after its PASS marker is expected.
Client retest evidence belongs below, separately from fixture results.

Client follow-up: run-e40s9dxp (The Hollow details) still hit the old worker fault
before blitting. run-6nhm73df (Steal An Egg) rendered populated details and emitted
an experience-start notification after Play, then hit the same worker fault.
Neither run logged a blit transfer: actual-client traversal of the former null
call remains unverified. The new graphics behavior is proved by the native GPU
fixtures, not by inferring success from the absence of another PC0 crash.
