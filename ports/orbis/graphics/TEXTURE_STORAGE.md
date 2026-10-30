# Bounded immutable 2D texture storage

`glTexStorage2D` allocates all requested levels for GL_TEXTURE_2D in one
transaction. Supported internal formats are R8, RG8, RGB8 and RGBA8, represented
by RGBA8 CPU/native storage with missing color channels zero and missing alpha
one. Dimensions are limited to 2048 and the total CPU texture budget
is 512 MiB (see [CPU_TEXTURE_BUDGET.md](CPU_TEXTURE_BUDGET.md)). Allocations, including replacement of existing mutable mip chains,
update the budget only after all allocations succeed.

Immutable dimensions, internal format and level count cannot be redefined by
TexImage2D, CopyTexImage2D or CompressedTexImage2D. TexSubImage2D updates any
allocated level with the matching RED/RG/RGB/RGBA external format and
UNSIGNED_BYTE data, honoring unpack alignment. Other format/type conversions
remain rejected. The native snapshot path uploads each mip level separately;
NPOT dimensions and deliberately short chains work, and LOD clamps to the last
allocated level. Later CPU writes and deletion preserve submitted snapshots.

GetTexParameteriv/fv query immutable format/levels and the existing filter/wrap
parameters. TexParameteriv delegates the existing scalar validation. These are
bounded query/setter subsets, not complete GLES parameter coverage. Mutable
TexImage2D also recognizes R8/RG8 using the same channel conversion.

GenerateMipmap respects the immutable level count and replaces only those lower
levels. NPOT 2D generation and manual mip uploads are supported; see
`MIPMAPS.md` for edge-sensitive reduction tests. Mutable nonzero-level uploads remain unsupported. Cube, 3D/array,
compressed, sRGB, integer and floating-point immutable storage are not provided.
RGB8/R8/RG8 framebuffer attachments are explicitly unsupported; RGBA8 retains the
existing level-zero attachment path. CPU uploads after native render-target
promotion still fail explicitly, and nonzero-level framebuffer attachment/copy
is not added. This increment does not establish render-to-mip behavior.

Reference: Khronos OpenGL ES TexStorage2D reference page:
https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glTexStorage2D.xml
The supported subset is deliberately narrower than its full format/target table.

## Verification

The integer/vertex fixture samples each level at an explicit LOD, with distinct
byte-exact colors, for all four formats at 4x4 (3 levels), 3x5 (3 levels), 8x4
(2 levels) and 1x1 (1 level). Checks cover:

- Missing channel defaults, independent mip contents and last-level clamping.
- Replacement of mutable storage/mips and exact CPU allocation accounting.
- Invalid level counts, unsized formats, redefinition attempts, out-of-range
  uploads and preservation of texture revision after rejected mutations.
- Mid-flight mip updates and deletion preserving old readbacks, then new writes
  appearing on the next draw.
- Generation confined to a short immutable chain without changing its size.
- Immutable parameter queries and rejection of storage on the default object.

Both normal and integer-uniform varying-control modes pass. Independent GL, EGL
and renderbuffer regression runs, host CTest and the required release/workspace
checks are recorded in verification.json `texture_storage` with exact hashes.
Cordial MCP cannot attach to this standalone Orbis fixture, so the bounded
emulator runner and synchronized guest pixel readback are used instead.

There is no real-client rerun, Roblox frame, physical PS4 result or GLES3
conformance claim. The capability strings remain unchanged. Name coverage is
173/246; 73 missing names are neither a completion estimate nor a list of calls
Roblox necessarily uses.

Packed single-level RGB10_A2 2D storage is now implemented separately from the
byte-normalized formats above; see [RGB10 targets](RGB10_TARGETS.md) for exact
GPU precision tests, native format handling and remaining restrictions.
