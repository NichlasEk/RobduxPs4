# ETC2 uploads in the Orbis bridge

The real client uses immutable 2D storage followed by compressed mip uploads in
GL_COMPRESSED_RGB8_ETC2 (0x9274) and GL_COMPRESSED_RGBA8_ETC2_EAC (0x9278).
These calls previously failed with GL_INVALID_ENUM and left empty samplers.
The bridge now expands those formats to RGBA8 CPU storage and uses the existing
native mip upload path. The compressed source identity stays separate from the
native representation. Decoded storage is charged at its full RGBA8 size.

Only these two linear formats and immutable 2D storage are added. Compressed
cube/3D textures, sRGB formats, signed EAC channels, mutable compressed image
allocation and generated compressed mip chains remain unsupported. No broader
compression extension is advertised. Block alignment, cropped edge updates,
level bounds, exact payload length and revision preservation are checked before
mutation. The Khronos glCompressedTexSubImage2D reference permits cropped edge
blocks when offset plus extent reaches the mip edge.

The detex subset is pinned by third_party/detex/ORIGIN.json and retains its ISC
licence. Local changes replace undefined signed selector shifts and negative
signed-delta shifts with equivalent unsigned masks/multiplication. The upstream
hashes and adapted hash are recorded separately. No engine shaders or proprietary
texture assets were copied.

## Verification

Native before control run-wo30f9zu fails at ETC2 storage allocation. After control
run-d4m7nz7c passes the complete GPU fixture: both formats, three mips of a7x5
texture, exact alpha, cropped bottom-right updates and rejected requests leaving
the texture revision unchanged. Final decoder adaptations require the final run
run-5ywhipl0, which passes the full GPU fixture with validation and cleanup.

The standalone etc2_reference_test.c compares8192 deterministic random blocks
against native GLES3 GPU pixels, covering all five ETC2 colour modes. It uses
synthetic data because the Cordial MCP cannot test an independent block decoder.
The reference explicitly disables sRGB encoding where EXT_sRGB_write_control is
available; initial reference repeats without this control produced differing
readbacks. With explicit control the final UBSan run and repeat both pass with
no UBSan diagnostics. Mode counts:4066,3413,257,240,216. Tested on RTX4090,
OpenGL ES3.2 NVIDIA615.78.08. Commands from the checkout root:

```sh
cc -O1 -g -fsanitize=undefined ports/orbis/graphics/etc2_reference_test.c \
  ports/orbis/graphics/third_party/detex/decompress-etc.c \
  ports/orbis/graphics/third_party/detex/decompress-eac.c \
  ports/orbis/graphics/third_party/detex/clamp.c -lEGL -lGLESv2 \
  -o build/etc2-reference-ubsan
build/etc2-reference-ubsan
```

Real run-jcc4d8bf joins at116.9s. Its trace records199 successful compressed
uploads and no compressed-upload errors. The rearmed window has no failing draw
calls. A fresh capture displays the textured Make a Zoo loading screen, but
this run does not establish that loading completes. It passes its300s observation
with runner termination -15; see results.json for cleanup. Missing /proc memory
files and unsupported posix_fallocate still appear in logs (see runtime/FALLOCATE.md).
The next graphics errors are culling enable and texture LOD bounds; cloud MRT
remains a shader compile gap. Physical PS4 is unverified.

One concurrent native retest (run-0wdzw0zc) fails before guest startup because
NVIDIA vkCreateDevice returns ErrorInitializationFailed, followed by an invalid
device VUID. That is not a guest decoder failure. Run GPU tests sequentially.
