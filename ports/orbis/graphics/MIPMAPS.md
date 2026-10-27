# Mipmap integration

## NPOT 2D generation (current increment)

The existing CPU reducer now also accepts non-power-of-two 2D dimensions.
Its integer source intervals include every edge texel when halving odd sizes;
each level rounds its channel averages to the nearest byte. This is the local
filter choice, not a claim that GLES requires these exact rounded values.
Cube generation retains its power-of-two restriction because of its padded atlas.
Compressed generation remains unsupported. No capability string changes.

The integer/vertex fixture verifies 3x5 and transposed 5x3 sources, all four byte
formats, mutable full chains and immutable full/short chains. Edge-only red and
blue components detect dropped final columns/rows; unequal green rows detect
incorrect reduction intervals. For RGBA8 the two first-level texels must read
(30,20,0,100) and (30,90,85,100), then the final level (30,55,43,100).
Other formats verify their missing-channel defaults. GPU readbacks also verify
that base uploads preserve old lower levels, explicit regeneration replaces them,
and a draw submitted before regeneration retains its previous snapshot. CPU
allocation accounting is checked before and after deletion. The Android guest
regression now samples a generated 3x5 chain rather than expecting its rejection.

The expanded fixture fails with the original POT-only guard (run-_lcx0vl5)
and passes after the guard is relaxed (run-mdpqemta). Exact hashes and regression
results are in verification.json `npot_mip_generation`. Cordial MCP cannot attach
to these standalone Orbis fixtures; the bounded runner and synchronized guest
readback are used instead. This is shadPS4 evidence, not physical PS4 testing or
a Roblox frame. The real-client GLES3 gate remains unresolved and was not rerun.

Reference: [Khronos GLES3 GenerateMipmap](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glGenerateMipmap.xml).
The sections below retain earlier implementation stages and their then-current
client blockers; their old NPOT restriction is superseded for 2D textures.

## Shared generation and cube chains (previous increment)

`glGenerateMipmap` is now in the ordinary GLES provider and proc lookup. The
Android guest uses that shared export, not a candidate-only registration.
CPU reduction handles each cube face independently. Generated lower levels
survive base-face replacement and are rebuilt only by explicit generation.
The bounded cube limit is 256x256 per face, advertised and enforced.

Native cube snapshots repack the six faces into a four-column, two-row atlas.
Each face occupies the middle of a doubled cell with replicated borders at
every level, so bilinear/trilinear taps cannot sample a neighbouring face.
GLSL cube selection uses the matching padded atlas coordinates. The final
logical 1x1 face remains a physical 2x2 cell. This does not implement seamless
cross-face filtering or cube framebuffer attachments.

All mip snapshots now use GNM display 1D thin (micro) tiling throughout. The
previous macro-to-micro path passed selected 2D samples but failed the cube's
spatially distinct lower-level faces. A solid red chain also sampled transparent
black until the sampler was clamped to level zero. Read-only inspection found
that shadPS4 computes smaller micro-tiled mip sizes but its macro detiler keeps
macro addressing. The local descriptor is explicitly created as micro-tiled
before memory requirements/allocation; GPA remains responsible for addresses.
Neither emulator nor SDK/donor source was changed. Earlier 2D pixel results
remain valid observations, but were insufficient to establish arbitrary spatial
correctness of the macro-to-micro path. Physical PS4 behaviour is unverified.

The NDK GPU fixture covers all six checkerboard faces, incomplete-cube rejection,
base replacement versus retained tails, regeneration, 24 near-corner samples
with linear mip filtering, ordinary base filtering, and 1x1/256x256 faces.
The existing 2048 2D, GPU-base freshness and four minification-filter tests remain.
Reports and exact artifact hashes are in verification.json `shared_mip_generation`.

The official client now reports **glReleaseShaderCompiler**, before constructors
or JNI_OnLoad. The first discovery run is build/mipmap-shared-client-discovery.log;
it intentionally fails the old expected-symbol assertion. No client frame,
gameplay, physical PS4 test or installable Roblox package is demonstrated.
Generation still rejects compressed and NPOT bases, matching this bounded ES2
path; explicit shader LOD bias remains unsupported by PSBC. Memory exhaustion and
all within-level filtering cases are not exhaustively tested.

## Full 2D size and between-level filters (previous increment)

The candidate now accepts the advertised 2048x2048 2D limit with twelve levels.
The immutable tiled allocation cap is 32 MiB; CPU/generated-level accounting and
frame/cache budgets remain in force. The NDK fixture uploads a 2048x2048 image
split red/blue, generates through 1x1 and verifies the purple final level. It also
samples both halves of the 64x64 level at rows beyond eight, and verifies rejected
2049-wide storage preserves the previous chain.

That maximum-size test exposed an address-layout bug hidden by the smaller
fixtures: at mip 5, (0,8), the coordinate helper produced offset 16640 for a
16384-byte surface. The bounds guard refused the upload. OpenGNM SurfaceInfo
selects a resolved tile mode for small mips, while TpInit uses the tile table's
original array mode when adjusting its parameters. The local uploader now
reinitializes its addressing context with SurfaceInfo.tilemode. GPU samples from
the affected nonuniform mip verify the result; the SDK/donor files are unchanged.
Failed diagnostics remain in build/mipmap-limits-address.log and
build/mipmap-limits-layout.log. The first proposed tileinfo-only correction did
not resolve the mismatch; the final code uses the resolved tile mode.

The native fixture supplies known-colour owned levels and exercises normal draw
snapshot upload with all four minification filter enums. Implicit scales 1.5 and
3 select fractional LODs: between-level linear filtering reads 106/149 blends,
while nearest-level selection reads pure green/blue. The independent control
forces nearest-level filtering and must fail line 65 with green instead of the
red/green blend. This tests interpolation between levels, not exhaustive
within-level bilinear edge behaviour. Exact reports/hashes are recorded under
verification.json mip_limits_filter_candidate.

Next: cube generation and cube sampling semantics before ordinary GL export.
The production client still stops at glGenerateMipmap. Resource-failure coverage,
physical PS4 results and explicit shader LOD bias support remain incomplete.

## GPU-authored bases (previous increment)

Generation now synchronizes a GPU-authored 2D base before reduction. The frame
owner submits/waits for pending commands, then captures the texture's actual
render target into a replacement CPU shadow. The capture names the texture
directly, leaving the user's framebuffer binding and GL_PACK_ALIGNMENT unchanged.
The old CPU shadow is replaced only after readback succeeds.

Beginning an offscreen render pass and writing a GPU copy destination mark the
base shadow stale and advance its revision. Before a draw samples such a texture
with a mip filter, it refreshes level zero before starting the new render pass.
Previously generated lower levels remain unchanged. Re-running generation
replaces them explicitly. The snapshot combines the current base with those
owned lower levels, keeping immutable submitted snapshots alive until their frame
fence. GPU-backed mip snapshots participate in the existing payload reservation;
non-mip render-target sampling retains the existing borrowed-view path.
The capture check is limited to actual 2D samplers, not unrelated unit bindings.

The NDK GPU fixture generates purple from red/blue GPU clears, verifies preserved
framebuffer/pack state, renders a new green base and sees green at level zero
while old mip levels stay purple, then regenerates green while a different output
FBO is bound. It also generates from a shader-written yellow base and a magenta
GPU copy destination. A stale-shadow control marks the old shadow current without
capturing and fails line 68: pixel 4,247,4 instead of 128,0,128, with GL_NO_ERROR.
Exact reports are in verification.json gpu_base_mip_generation_candidate.

The production client still stops at glGenerateMipmap; generation remains
candidate-only. Cube chains, the full 2048 dimension limit, fractional trilinear
pixel coverage and resource-failure injection remain. Capture is synchronous and
conservative per render pass; throughput is not yet measured. Explicit shader LOD
bias still fails PSBC import. No physical PS4 or client-start evidence exists.

## Owned generation candidate (previous increment)

The candidate now implements CPU-authored 2D glGenerateMipmap through the real
Android loader/GLES calls, with texture-owned lower levels, budget accounting,
rounded box reduction, generation revisions and normal draw snapshot upload.
The ordinary provider and proc lookup still do not export generation: GPU-authored
bases, cube chains and the advertised 2048 size limit remain incomplete.

Lower levels survive base subupdates until explicit regeneration. Replacing the
base increments its revision; existing lower levels retain their own dimensional
and internal-format metadata and mismatched chains are rejected until regenerated. Generating builds
a replacement chain before committing it, so validation/allocation failures
preserve existing levels. Object deletion and context teardown release the tail
and its accounting. Minification filter state now accepts all four mip filters;
the native helper selects the corresponding in-level and between-level filters.
The fixture currently verifies nearest-level sampling, not fractional trilinear
interpolation or all texture-format combinations.

The NDK fixture checks red/blue checkerboard reduction to purple, a green base
subupdate that leaves the old purple lower levels, a non-mip draw that sees green,
and regeneration that changes the lower levels to green. It also verifies
invalid target rejection, incompatible RGBA-to-RGB lower levels and successful
RGB regeneration, ES2 non-power-of-two/compressed-base rejection, a 1x8
chain, a 1x1 base, and deletion/reset accounting. Compressed base uploads now
retain an internal compressed-origin flag, rather than losing that distinction
after CPU decompression. Skipping generation must fail the first mip draw;
base-only sampler control still fails the independent five-colour upload test.
See verification.json owned_mip_generation_candidate for exact reports/hashes.
These are emulator GPU results, not physical PS4 or client startup.

The error/level-replacement contract follows the
[Khronos GLES2 reference](https://registry.khronos.org/OpenGL-Refpages/es2.0/xhtml/glGenerateMipmap.xml).
The official client still refuses relocation at glGenerateMipmap. Next integrate
synchronized capture of GPU-authored base contents and correct sampling after
further FBO writes, then cube/larger-image coverage before ordinary export.

## Native upload foundation (previous increment)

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
