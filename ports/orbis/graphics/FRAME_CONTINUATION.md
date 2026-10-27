# Continue a completed frame without presenting

The bridge no longer presents a completed frame merely because another draw
starts. `ps4glFrameBegin` resumes state 2 on the same context and acquired image:
it resets the completed command buffer, retires its snapshots, and starts a new
recording. An idle owner still acquires a new image normally. Recording/failed
owners and mismatched contexts are rejected. Existing submit waits establish
that the old resources are no longer in GPU use before retirement.

The resumed colour image transitions from PRESENT_SRC rather than UNDEFINED;
depth/stencil retain GENERAL instead of being discarded. Both receive dependency
barriers. Render passes already use LOAD/STORE. Explicit presentation remains the
only operation advancing the bridge's presentation count. No asynchronous owner,
concurrent contexts or GL sync objects are added.

## Default-image readback prerequisite

The new test exposed a separate defect: CopyImageToBuffer silently skipped
swapchain images because VideoOut owns their storage and `image->memory` is null.
The pinned native-driver adaptation now resolves `swapchain_address/size` for
these images and retains the existing format, usage, layout, range, surface-size
and GPU scratch-copy checks. Ordinary images continue using their bound allocation.
The donor checkout/archive are unchanged; only Robdux's generated command source
and private archive are adapted. Provenance remains in vertex-driver-origin.json.

Reading a full 1280x720 RGBA8 image then exposed a verifier defect: its 3,686,400
bytes exceed one 0x1ffffc-byte DMA packet. The old shadPS4 cache allocated a source
buffer sized to the first packet, too small for its whole-image download. The
later chunk consequently read stale data. `emulator/PARTIAL_IMAGE_DMA.md` records
the isolated fix and identical-guest before/after evidence. No game/client patch
or proprietary data is involved.

## Verification

The continuation fixture checks the default image through a GPU copy into a
readable texture and also checks an offscreen colour + depth/stencil framebuffer.
For both Finish and Flush it:

- Draws red while storing nearer depth and stencil value 7, then submits.
- Resumes and attempts a farther blue draw on the right half. Every pixel must
  remain red, proving retained depth and untouched colour.
- Resumes and draws nearer green with stencil EQUAL 7. The right half must become
  green and the left remain red, proving retained stencil as well as colour.
- Attempts blue with the wrong stencil reference; the red/green image must remain.
- Checks image identity and zero implicit presentations throughout; explicit
  presentation advances once, retires resources, and a second empty swap is inert.

An initial default-image copy before any resume distinguishes readback defects
from continuation defects. The old bridge fails the expanded continuation test;
the later readback diagnostic fails with the old verifier and passes with the
new verifier using the exact same guest binary. Final native regression runs and
artifact hashes are recorded under verification.json `frame_continuation`.
Cordial MCP cannot attach to standalone Orbis fixtures, so the bounded runner and
synchronized/raw guest readback are used. No real-client rerun, Roblox frame,
physical PS4 result or full GLES conformance is claimed.

The first host test run had 75 passes and one android_file_times failure at its
current-time bound (guest line 38). No runtime code was changed: five targeted
repeats and a full 76-test repeat passed. The precise cause of that transient
failure is unestablished; both initial and final evidence are retained locally.
