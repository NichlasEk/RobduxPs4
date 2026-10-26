# Native mip upload candidate

The current production client still stops at glGenerateMipmap. Generation is not
exported. This increment verifies the lower-level prerequisite: a fresh, immutable
RGBA8 texture can contain and sample multiple native tiled mip levels.

ps4gl-mip-vulkan.c uses the existing pinned Vulkan/OpenGNM stack without editing
or rebuilding the SDK or donor checkout. The normal linear upload path explicitly
rejects multiple levels, and GetImageSubresourceLayout reports only the base
pitch. The candidate instead allocates an optimal-tiling image, maps coherent
host-visible memory, calculates each mip's actual size/offset and each texel's
GPU address with OpenGNM, and writes before the image is ever submitted. The
view spans the chain and the sampler permits LOD 0 through levels-1. An upload
command transitions host writes for shader reads and completes before use.
No host writes are made into an image already used by a draw.

The native helper currently accepts RGBA8 2D, one layer/sample, dimensions up to
1024, at most eleven levels and an allocation capped at 16 MiB. It validates
level pointers, maximum level count, non-overlapping per-level extents and every
pixel address against the allocation. Input arrays are trusted native caller
buffers, not unchecked Android pointers. The caller supplies an empty snapshot,
owns cleanup on failure, and must enforce the renderer's aggregate cache budget.
Normal GL texture ownership, mip generation, mutation invalidation, filter state,
GPU-authored base-level capture, cube chains, and larger dimensions are next work.
Do not advertise glGenerateMipmap based on this upload-only test.

The native fixture is run after the existing NDK renderbuffer fixtures. It creates
a 16x16 chain down to 1x1, with red, green, blue, yellow and magenta levels. The
candidate snapshot is installed into the real renderer's cache, using the source
texture's identity/revision/filter key. A shader scales texture coordinates by
1,2,4,8,16, exercising implicit derivatives and real GPU sampling/readback. Each
level must return its distinct colour. Deleting the source retires the snapshot;
context reset also checks zero cache accounting. The negative control replaces
only the sampler with maxLod=0 and must read red at level 1 instead of green.
This is emulator GPU evidence, not physical PS4 or Roblox rendering.

The first shader used texture2D(image, uv, bias). Its GLSL compilation succeeded,
but native program import failed: the Vulkan log reports PSBC fragment compilation
result 7. The implicit-LOD fixture succeeds. Explicit bias therefore remains a
separate, observed compiler limitation; this change does not implement it.
Diagnostic logs: build/mipmap-upload-first.log, build/mipmap-upload-link.log;
first passing run: build/mipmap-upload-implicit.log. Final reports and artifact
hashes are recorded in verification.json under native_mip_upload_candidate.

## Reuse and notices

The bounded per-mip/per-texel addressing approach follows
Doom3-Ps4/patches/ps4-native/vulkan-ps4.patch, the static texture helper beginning
at line 1625, inspected at donor HEAD 446a443f2073b93f972f628cfb1a6aff620951a5.
This implementation deliberately does not import its address cache or DMA helper:
the image is immutable and unused when mapped. The existing ScummVM-derived
snapshot allocation/transition/lifetime code supplies the surrounding path.
Port helper notice: ps4gl/LICENSE.MIT; Vulkan/OpenGNM notice:
ps4gl/LICENSE.vulkan-ps4. The native driver structs used here are a private pinned
ABI; changes to that dependency require a rebuild and renewed pixel verification.
