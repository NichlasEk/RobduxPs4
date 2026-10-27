# Uniform reflection for the supported shader subset

Three entries are now connected to validated program reflection:
`glGetUniformIndices`, `glGetActiveUniformsiv`, and `glGetActiveUniform`.
`glGetProgramiv` also exposes ACTIVE_UNIFORMS and ACTIVE_UNIFORM_MAX_LENGTH.

Public indices form a dense sequence independent of internal uniform locations.
Compiler helper fields such as the FragCoord transform and texture-atlas sizes
are filtered out. Uniform-block member-index lists use the same public mapping.
Default uniforms, supported samplers and named-block members share the index
space. Ordinary `glGetUniformLocation` continues to exclude named-block members.

Queries report source types, element counts, canonical names (arrays use [0]),
name lengths, block indices, byte offsets, array strides, matrix strides and
row-major state. Block layout comes from the SPIR-V reflection used for drawing.
Only column-major mat4 is currently accepted, with a validated 16-byte column
stride. Default-block index/offset/strides are -1; non-array/non-matrix members
inside named blocks have zero corresponding stride. Row-major state is false
for supported types. No unsupported layout is invented.

Array base names and [0] names resolve to the same index. Unknown/helper names
return INVALID_INDEX. Batch queries validate all indices before writing output;
invalid enums, indices or counts leave output unchanged. Name reads honour the
capacity, terminating NUL and optional returned length, including zero capacity.

These rules follow [OpenGL ES 3.0.6, section 2.12.6](https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf).
The existing bounded compiler still determines which declarations are retained;
this increment does not implement general dead-uniform elimination, arbitrary
interface blocks, unsupported sampler types, live-program relinking, or query
state after a failed link. The supported query path requires a linked program.
Version strings remain unchanged and this is not full GLES3 reflection/conformance.

## Verification

The native integer/VAO/UBO probe enumerates thirteen members in the mixed
192-byte block, queries types/offsets/strides/sizes and packs GPU data using the
returned layout. Independently specified std140 offsets and poisoned padding
check the metadata before the existing GPU colour and 32 bit-corruption tests.
Canonical names, lengths, array aliases, signed/unsigned types, row-major flags,
block member indices, zero-capacity/truncated names and atomic error output are
checked. A separate shared mat4/array/default-uniform shader uses FragCoord to
force an internal helper: four public uniforms remain visible out of five internal
records. Shade's member index must account for the removed helper.

Exact native run hashes, legacy GL/EGL/renderbuffer regressions, host CTest and
serial Rust workspace results are in verification.json `uniform_reflection`.
MCP cannot attach to standalone native probes; synchronized shadPS4 GPU readback
is the observation route. No client disassembly was needed. Real-client GLES3
capability refusal remains the last client observation; no new Roblox frame or
physical-console result is claimed.
