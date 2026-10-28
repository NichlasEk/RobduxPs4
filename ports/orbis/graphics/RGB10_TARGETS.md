# Packed RGB10_A2 targets

The bridge now implements bounded immutable RGB10_A2 2D storage with one level.
The CPU shadow retains packed 10/10/10/2 components. Native images, views and
colour/depth render passes use A2B10G10R10_UNORM_PACK32. Pipeline variants already
include the render pass in their key. Passes are destroyed with the context.

RGBA/UNSIGNED_INT_2_10_10_10_REV subuploads retain every bit. Packed readback
returns native words; RGBA/UNSIGNED_BYTE readback converts after the completed
GPU readback. Texture snapshots preserve the format. CPU-authored textures use
the existing tiled uploader because the donor's linear-image path accepts only
RGBA8. GPU-authored textures borrow their actual render-target view.

The private, hash-checked driver overlay extends three format guards: buffer to
image, image to buffer, and colour attachment meta-clears. The transfers already
copy raw four-byte pixels and the meta-clear uses a format-specific render pass
and shader pipeline. Donor source and archives remain unchanged. No pixel data
is interpreted as RGBA8 on the packed path. Cross-format framebuffer copies,
packed cube/multilevel storage, automatic packed mip generation and mutable
packed TexImage2D remain explicitly unsupported.

The same client run exposed a separate DEPTH_COMPONENT32F renderbuffer rejection.
This enum now selects the existing native D32_FLOAT_S8 image with only its depth
aspect exposed to GLES. Format and depth/stencil size queries retain this
identity. No depth-texture or shadow sampler support is claimed.

## Evidence

The existing NDK renderbuffer fixture checks packed upload, exact GPU clear and
shader output, byte readback conversion, depth rejection, component queries,
and sampling both a GPU-written texture and a fresh uploaded texture. Colours
include 513/1023 and 2/1023; the sampling shader checks their reconstructed
10-bit values within 0.25, so an RGBA8 intermediate cannot pass.

- `run-57fpbaql`: complete renderbuffer fixture passes, including packed sampling.
- `run-fxay48vf`: final fixture also verifies DEPTH_COMPONENT32F allocation,
  queries and equal-depth rejection.
- `run-qgxeate2`: negative control forces RGBA8 native storage; exact GPU readback
  fails at line 69, returning `aac20080` instead of `b0900a01`. Original source
  was restored and all native probes rebuilt.
- `run-ylcaigbn` and `run-38vqtana`: intermediate failures exposed the native
  command format guards. Merely adding image/render-pass formats was insufficient.
- `run-b76m90bn`: GPU-target sampling passed, but the uploaded texture could not
  use the donor linear-image path. Routing it through the tiled uploader fixed it.

The Cordial Linux MCP cannot attach to these standalone Orbis executables; the
existing native runner and Android-loaded GPU fixture exercise the actual bridge.
Logs, client input and crash dumps remain local under ignored build storage.

## Client boundary

`run-ab5hy5_u` accepts the client's RGB10_A2 2D allocations and reports eight
small framebuffers complete. Its 1280x720 colour allocation succeeds, but the
main framebuffer still fails because DEPTH_COMPONENT32F had not yet been wired.
This run no longer exhibits the earlier read from 0x91; it later calls address
zero after framebuffer/viewport/scissor setup. Read-only crash inspection shows
arguments `(1, pointer, 0x8ce0, 4, 0, 0)`, consistent with a missing glDrawBuffers
call, but that identity is **INFERRED**, not yet proved by an implementation/control.
The previous dump confirms a null base plus offset 0x91, not its root cause.

Production version strings remain unchanged. No real Roblox frame or physical
PS4 result is established by these fixture pixels.

The final diagnostic run `run-lylszpam` accepts both the 1280x720 RGB10_A2 and
DEPTH_COMPONENT32F allocations and reports their framebuffer COMPLETE. The main
colour error is absent. It continues to an unsupported R8 highlights target;
RG8 shadow and cube environment configurations also remain unsupported. Its
44,367-line trace is uncapped and contains zero draw calls. It still terminates
at a null call after viewport/scissor setup, before any Roblox image.

Host tests: 76 passed. Release Rust workspace: 1,885 passed, 38 ignored;
release build passed with existing warnings. See `../verification.json` for
final native regression run IDs and artifact hashes.

Production lifecycle control `run-3f82671z` passes with the original GLES gate
and teardown. Native integer vertex, GL, EGL and shader regressions pass in
`run-fd8_k89f`, `run-3vktqm8_`, `run-qlpjsior` and `run-vps1255u`.

Later work reaches a [visible client frame](FIRST_CLIENT_FRAME.md), implements
R8/RG8 attachments and exercises RGB10 sampling at 1280x720.
