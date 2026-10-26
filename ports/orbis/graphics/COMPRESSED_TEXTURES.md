# Compressed base texture updates

The bounded 2D base-image adapter decodes S3TC BC1 RGB/RGBA, BC2 and BC3 into
owned RGBA8 storage. Compressed subimages now share the same decoder. Original
compressed format is retained separately from the physical RGBA format, and is
cleared by ordinary base replacement. This permits exact format-match validation.

Updates validate storage, offsets, dimensions, block alignment, edge exceptions
and compressed byte count before allocating or changing any pixels. Decoding uses
a temporary buffer; the existing subimage path applies the validated rectangle
and advances the texture revision, invalidating cached GPU snapshots. Unpack
alignment is restored. Errors and zero-area updates leave the image unchanged.
The alignment/edge rules follow the [Khronos S3TC extension](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_texture_compression_s3tc.txt).

The Android NDK fixture checks all pixels after a bottom-right update in both
8x8 and 6x5 images for each of the four formats. It covers alpha in BC2/BC3,
untouched regions, snapshot refresh, unpack state, zero-area updates and rejected
updates (alignment, truncated data, bounds, mismatched format, and an ordinary
RGBA replacement). Discarding the validated update fails with red instead of
green at fixture line 43. Exact reports and hashes are in verification.json
under compressed_subimages. The native GL/EGL/renderbuffer/mipmap regressions
also run; these are emulator results, not physical-console proof.

Only GL_TEXTURE_2D level zero is implemented. Compressed mip chains, cube faces,
other compressed formats, exhaustive decoder interpolation/alpha-index tests
and allocation-failure injection remain outstanding; the S3TC extension string
is not advertised. Official client relocation now stops at glPolygonOffset,
before constructors or JNI_OnLoad. No Roblox frame or gameplay is demonstrated.
