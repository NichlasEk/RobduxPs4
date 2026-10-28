# First visible Roblox client frame in shadPS4

On 2026-10-28 the official Android client rendered its own readable warning page
at 1280x720 through the Orbis bridge. The page requests a device update because
Android 6/7 are unsupported. This is client UI, not gameplay or physical PS4 proof.
The explicit diagnostic GLES3 version override is still required; production
capability strings remain unchanged.

Two independent runs, `run-zxapb2pz` and `run-vod0v4_y`, completed five seconds of
Activity observation, four EGL presentations and teardown. Each uncapped GL trace
contains 31 DrawArrays and 209 DrawElements calls. Their frame 2 and frame 3 PPM
files are byte-identical across both runs:

`9e6a5efdf179c66b8a706adc381b8dd3414f5d649cf514f1f6da4dcc40ae86d9`

The PPM is 2,764,816 bytes. Screenshots and client material stay in ignored local
build storage; `build/first-roblox-frame.png` is the inspected image. The runner's
`rendered_frame_verified` remains false because it does not automatically inspect
pixel meaning. The manual visual acceptance and hashes are recorded separately
in `../verification.json`.

## Changes that reached the frame

- DrawBuffers implements one colour output and NONE, with selection owned by
  each framebuffer and independent of ColorMask. Disabling colour still permits
  depth writes. Queries report the selected output and maximum of one.
- ClearBufferfv, stencil ClearBufferiv and ClearBufferfi reuse actual native
  clears while preserving persistent clear values and respecting existing masks.
  Partial colour/stencil masks retain the existing explicit rejection.
- InvalidateFramebuffer validates the supported target/attachments and retains
  contents. This is a discard hint, not a promise to erase or free GPU storage.
- R8/RG8 attachments use expanded RGBA8 storage with invariant absent channels:
  missing colour zero, alpha one. Initial uploads, clears and pipeline write
  masks preserve these values, including destination-alpha blending. Component
  queries report logical channels. Cross-channel-format copies remain rejected.
- Floating shader inputs accept signed/unsigned 8/16/32-bit vertex data, with
  normalization, signed-minimum clamping, unaligned reads and range validation.
  Integer shader inputs retain their separate integer conversion path.
- Immutable RGB5_A1 storage and 5/5/5/1 uploads decode to RGBA8 shadows, preserving
  one-bit alpha, row padding and mip levels. This removes the 114 rejected packed
  uploads observed before the change.

## Capture contract and corrected evidence

Diagnostic presentation captures wait for the frame fence and read the native
swapchain image before presentation, without rebinding guest GL state. The
readback is validated over all 1280x720 pixels with a known blue image and red
bottom-left rectangle. PPM rows retain native top-left orientation. Capture files
are mode 0600 and bounded to frames 0-3, 7, 15 and 31. The trace is bounded to
262,144 records. Activity observation defaults to five seconds; the runner can
explicitly select 1-60 seconds with `--client-observation-seconds`.

**Retracted evidence:** earlier diagnostic client runs used the emulator's
`readbacks_mode=0`, unlike GPU fixtures using precise mode 2. Their noisy capture
files do not establish corrupted rendering. The runner now also selects mode 2
for diagnostic client capture and records it in results. With that correction,
the same capture path yields the readable Roblox page in two runs. Do not use
`run-63v2yip_`, `run-tr33cw7g`, `run-7mwo967i` or `run-s3i218rl` screenshots as
GPU image acceptance evidence.

## Controls and remaining work

Native tests verify NONE/depth writes, clear-value preservation, stencil tests,
R/RG channel invariants, normalized/raw vertex inputs, full-frame capture,
1280x720 RGB10 target sampling, packed row padding and mip/alpha sampling.
Negative controls fail when draw selection is ignored (`run-s87eivmh`), R/RG
channel masks are removed (`run-snakhqj7`), normalization is disabled
(`run-99ewzai7`), or packed alpha is forced to one (`run-pi2zpj38`). All changes
were restored before final builds. Final run IDs are in verification.json.

The next visible blocker is the Android-version warning. Orbis currently leaves
both DeviceStaticParams.osVersion and DeviceParams.osVersion empty. The existing
Linux bridge documents these fields as API-level strings (33), not Android
release names. No version claim has been added to the production Orbis profile.

Longer stability is not established: the 30-second mode-0 run `run-s3i218rl`
returned to the earlier read fault at 0x91 after presentations. A separate
intermediate run `run-juuwt77e` exhausted flexible memory during shader linking.
Cube framebuffer/copy paths, depth textures, sampler LOD parameters and many
shader configurations still have explicit gaps. No login, gameplay or physical
console acceptance is claimed.

The Linux Cordial MCP cannot attach to standalone Orbis probes; the existing
native runner and NDK-loaded fixtures are the relevant instruments here.
