# Synchronous command completion

`glFinish` is now exported through both provider tables. It calls the frame
owner, which submits recording commands and waits for its queue fence. Already
completed submissions are not submitted again. Idle calls do not acquire a
swapchain image. The callback is installed both on initial startup and reset.
Missing ownership of a recording command buffer, a failed owner, or a failed
submission returns INVALID_OPERATION instead of silently claiming completion.
The existing owner retains its bounded five-second fence timeout and marks
actual Vulkan failures as poisoned; this change does not recover a lost device.

`glFlush` previously only checked that it was outside an immediate-mode Begin/End
pair, leaving commands recorded until a later swap/readback. It now uses the
same synchronous completion path, so commands make progress without a later GL
call. This waits more than an asynchronous flush needs and can reduce throughput;
no asynchronous submission/performance claim is made.

References: [Khronos Finish](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glFinish.xml)
and [Khronos Flush](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glFlush.xml).

## Verification

The native integer/vertex fixture draws red, green and yellow for each function.
It calls raw PS4GL ReadPixels, deliberately bypassing the bridge wrapper that
normally submits pending commands before readback. Before completion this path
rejects recording and preserves its output canary. After Finish/Flush the same
path returns the exact GPU colour. Checking the recording state alone would not
prove the GPU had executed the commands; the pixel check is essential.

Missing-owner and explicitly failing-owner controls return errors while keeping
the recording intact, then restoring the real owner completes that same draw.
These controls do not simulate an actual Vulkan device failure. Repeated calls
leave the completed frame, snapshot count and presentation count unchanged.
Explicit presentation subsequently advances the count once and retires the
snapshots. Idle calls between frames leave presentation and acquisition idle.

Both normal and varying-control runs pass, with separate GL/EGL/renderbuffer
regressions and required host/release/Rust checks recorded in verification.json
`command_completion`. Cordial MCP cannot attach to the standalone Orbis fixtures;
the bounded emulator runner and raw guest GPU readback are used instead.

## Remaining limits

This is the existing single-context, single-queue owner. Synchronous GL sync objects were subsequently added in SYNC_OBJECTS.md;
cross-context ordering and worker-thread submission remain unsupported. Finish/Flush itself
does not present. Same-frame continuation was subsequently implemented and GPU-tested in
`FRAME_CONTINUATION.md`: a new recording retains the acquired image and retires
completed snapshots without presenting. The original completion fixture still
tests explicit presentation between its batches.
Framebuffer readback is still limited to supported offscreen colour targets.
No real client was rerun, capability strings remain unchanged, and neither a
Roblox frame nor physical PS4 operation is established.
