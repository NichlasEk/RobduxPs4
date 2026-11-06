# Cube and volume textures through the native graphics bridge

The real client previously stopped at a null function pointer immediately after
binding GL_TEXTURE_3D. Read-only inspection of its retained emulator crash dump
shows arguments `(GL_TEXTURE_3D, 1, GL_RGBA8, 1, 1, 1)`, matching glTexStorage3D.
The resolver had reported that entry point unavailable. The corrected diagnostic
run calls glTexStorage3D and glTexSubImage3D successfully, then continues through
scene initialization. No client code was patched or copied into the repository.

## Cube storage and sampling

TexStorage2D now allocates all six cube faces and requested mip levels atomically
in the existing CPU representation. Faces must be square powers of two up to 256;
normalized R8/RG8/RGB8/RGBA8 formats reuse existing conversion and budget checks.
TexSubImage2D accepts individual cube faces, computes a face-local range and
mip offset, and advances the texture revision. Generated mip levels and other
faces remain independent of a later base-level update. Invalid levels/ranges,
redefinition of immutable storage and unsupported inputs remain errors.

The bounded ES300 translator maps cube `texture` and `textureLod` calls to the
existing padded atlas projection. Explicit LOD reaches the native textureLod
operation; it is not replaced by derivative-based sampling or a fixed mip.
The padded atlas protects neighboring faces at small mip sizes. Existing ES100
cube sampling retains its old path.

The native fixture samples all six faces at integer, fractional and clamped LODs
with independently specified mip colors. It also checks partial updates, a draw
recorded before mutation, later updated pixels and untouched higher levels.
A deliberately fixed-zero LOD implementation fails this fixture.

## Native 3D volumes

TexStorage3D and TexSubImage3D implement immutable normalized byte volumes with
real allocation, range checks, row alignment, per-level depth reduction and
revision tracking. The bounded dimension limit is 128 per axis. Separate 3D
bindings, queries, deletion, sampler reflection and uniform-type reporting retain
texture identity. CPU slices are stacked vertically for existing byte accounting;
the native descriptor and sampler retain all three dimensions.

Uploads use actual GNM 3D images and thin micro tiles, not a flattened 2D sampler.
The existing direct tiled uploader handles each voxel and each mip. Two observed
limitations in the pinned donor address helpers required local handling:

- Its mip-offset helper keeps base depth at every mip. Our volume path computes
  the size from the correctly reduced per-level tiling parameters and accumulates
  the chain exactly as the GNM allocation routine does.
- Its tiled coordinate helper passes padded depth as the sample count. For the
  explicitly selected one-sample thin micro tiles, our path computes the XY
  address with one sample and adds the independent Z slice stride. Bounds remain
  checked against the level size and allocation; no out-of-range write is allowed.

The donor shader compiler also intentionally admitted only sampler2D. A private,
reproducible archive copy widens that resource check to plain non-array, non-shadow
float fragment sampler3D. Descriptor, stage, target and operation checks remain.
The NIR/ACO backend already handles those 3D operations. The donor checkout and
archive are unchanged; source/archive/configuration hashes are pinned in
volume-compiler-origin.json. prepare-volume-compiler.py compiles just the reviewed
source copy with the donor flags and preserves its C11 thread-symbol namespace.

The 4x3x2 GPU fixture checks every voxel, three mip levels, mutation after a recorded
draw, Z interpolation, repeat addressing, invalid ranges, immutable redefinition,
normalized R/RG/RGB uploads with padded rows and CPU storage cleanup. A control
which drops the Z slice offset fails. Other image kinds, integer/shadow samplers,
mutable TexImage3D, automatic volume mip generation and volume sampler objects
are not added by this change; do not claim full GLES3 support.

## Real-client result and remaining work

The cube-only experiment (`run-qp4pho4_`) reaches 263 successful shader compiles,
with cube storage/subimages no longer producing their previous enum errors.
The volume experiment (`run-srvg3mtv`) reaches 370 successful shader compiles and
returns from AppBridge startup. Its trace is not capped. The previous null call
is absent, but that bounded observation run times out. The longer final run
(`run-v2kyalw3`) repeats 370 successful compilations and observes 17 program-link
calls, but no draw call. It later faults reading address 0x91 from a nonzero code
address and exits 133. This is a new, unresolved fault, not proof of a framebuffer
error causing the crash. No Roblox frame is verified.

The first observed framebuffer probe requests RGB10_A2 (0x8059), which the
normalized eight-bit storage backend rejects. The actual 1280x720 main color
buffer requests the same format and becomes incomplete. Shadow/depth attachment
combinations also remain unsupported. Replacing RGB10_A2 with RGBA8 while
reporting success would conceal a real precision/format gap; it is not done.

Cordial's Linux MCP cannot attach to standalone Orbis executables. Verification
therefore extends the existing isolated runner and native GPU fixtures. Detailed
positive/negative runs and hashes are in verification.json `cube_volume_textures`.
All client captures and crash diagnostics remain local under ignored build/.
Production version strings remain unchanged. No physical PS4 result or Roblox
image is claimed.

Final verification passes 76 host tests, 1,885 release Rust tests (38 ignored),
the release build and five native graphics/compiler probes. The production client
control retains its GLES3 gate and completes its lifecycle. Negative cube-LOD and
volume-Z controls fail, as does the original compiler guard control. Name coverage
is now 188/246 core entries (58 missing); this is not semantic conformance.

The later [RGB10 target increment](RGB10_TARGETS.md) implements packed single-level
2D colour targets and DEPTH_COMPONENT32F renderbuffers. The framebuffer rejection
described above records this cube/volume increment, not the latest target support.


## Volume framebuffer layers (2026-11-06)

`glFramebufferTextureLayer` now attaches a layer of the existing normalized,
immutable 3D texture storage to colour attachment zero. Read and draw framebuffer
bindings are selected independently; attachment queries report the selected
layer and mip. Rectangular dimensions and shrinking mip depth are preserved.
Out-of-storage mip/layer selections remain incomplete attachments, and invalid
arguments preserve the previous attachment. Detaching ignores level/layer.

The implementation shares the existing cube-slice ownership path: a slice has
its own 2D render target and completed GPU writes are read back into the parent
before target changes. Updating an active volume via TexSubImage3D also performs
that synchronization. Readback from another framebuffer first preserves the
current draw target, including when both attachments refer to the same parent.
Parent revisions invalidate cached uploads; sampling the active attached parent
is explicitly refused as feedback. No fence or resource-lifetime rule is relaxed.

This adds the supported 3D colour subset, not texture arrays, depth/stencil
layer attachments or full GLES3 conformance. Synchronous slice writeback remains
a possible performance cost. Public API semantics were checked against the
[Khronos ES3 reference](https://registry.khronos.org/OpenGL-Refpages/es3.0/html/glFramebufferTextureLayer.xhtml).

Motivation: two local client crashes had null PC and the same caller, with
arguments matching this previously unavailable API. That observation is an
inference about the callee, not a proven root cause. Pixel correctness and a
successful launch alone do not establish that the intermittent crash is fixed.


Native run-g056v2q6 passes the complete integer/graphics fixture with Vulkan
validation and cleanup; no VUID/threading diagnostics were found. The new test
checks four mip levels of an 8x4x4 volume, independent layers, read/draw bindings
and queries, GPU clear followed by CPU subimage update, invalid/incomplete
attachments and detach. The resulting volume is sampled through the real GPU
upload path into another framebuffer; modified green and neighbouring blue
remain distinct. Active-parent feedback is rejected. The earlier fixture
run-k669mw0c passed the direct-read subset; intermediate extended tests exposed
a missing finish in the test's raw readback path, corrected before the final run.
All 88 host tests, Rust release build and 1,885 serial workspace tests pass
(38 ignored). The standalone Orbis runner is used because this executable has
no Cordial MCP endpoint.

Game run-s7bm30rc reaches the world and completes the 360-second observation,
activity teardown and guest finalizers with emulator exit 0 and cleanup. Core
lookup is now available/traced; no actual layer call appears in the bounded
trace, which reaches its cap after both explicit rearms. Therefore this run
does not prove the earlier faulting path was exercised or the crash fixed.
With both optional caches enabled, a 45-second/450-event window measures
7.799 presentations/s at about 427 draws/frame (330 accepted frames, no capture
windows). This is a continuity check, not an isolated before/after performance
comparison for the layer change. A fresh W press/release moves the character;
markers are removed afterward. No test emulator remains and the unrelated
emulator is untouched. Original PKG and physical-console status are unchanged.
Artifacts: build/volume-layer-client.elf, build/volume-layer-world-phase.json,
build/volume-layer-world-summary.json and private frame-split-volume-layer-*.png.
