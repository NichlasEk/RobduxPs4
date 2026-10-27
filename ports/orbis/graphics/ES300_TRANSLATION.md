# Bounded GLSL ES 3.00 translation

The existing glslang compiler and PS4 Vulkan backend are reused. New translation
connects ES300 source to the integer attributes/instancing driver adaptation.
The ordinary `glShaderSource` -> compile -> link -> draw path is exercised by
`integer_vertex_probe`; it no longer imports hand-written Vulkan GLSL.

## Supported and rejected forms

Original source is validated as its declared language before rewriting to
Vulkan GLSL 450/SPIR-V. The new supported interface subset is:

- Vertex `in` float/vector or signed/unsigned integer scalar/vector attributes.
- Explicit `layout(location=N)` attributes, limited to slots 0..7. These take
  precedence over `glBindAttribLocation`; automatically assigned attributes
  reserve explicit and API-bound slots. Collisions fail rather than alias.
- Float/vector vertex `out` and fragment `in`, matched by name and type.
- One fragment `out vec4`, implicit or explicit location zero.
- Vertex `gl_InstanceID` and `gl_VertexID`, translated to Vulkan instance/vertex
  indices. Native draws use firstInstance/baseVertex zero. The existing draw
  path preserves nonzero array-first IDs with explicit indices.
- Ordinary function `in`/`out` parameters are not mistaken for global interfaces.
  Existing bounded default-uniform handling remains available.

Flat/centroid/explicit smooth qualifiers, integer varyings, interface blocks,
matrix/array attributes, multiple color outputs and modern sampler types
are outside this increment. Modern cube texture calls are not implemented.
Unsupported forms fail during translation/compilation/linking; there is no
claim that arbitrary ES300 shader source works. Bounded std140 uniform blocks
were added in the next increment; see `UNIFORM_BLOCKS.md`. Precision remains subject to
existing 32-bit translation/backend behavior. GL/shader version strings remain
unchanged; neither this probe nor SPIR-V validation is GLES3 conformance.

## Evidence

Host/native `shader_probe` compiles and links an ES300 pair twice across compiler
reinitialization. Explicit locations override conflicting API bindings.
Negative pairs cover type mismatch, missing producer, nonzero fragment output,
unsupported interpolation, uniform blocks and mixed legacy/modern versions.
Both generated ES300 modules and legacy modules pass `spirv-val` for Vulkan1.0.

Native `integer_vertex_probe` tests all six integer storage formats and exact
extremes, constants, canaries and ranges, four instances and IDs, divisor one
versus two, three index widths and offsets, sparse/reordered attributes, and
zero/negative counts. Shader expressions compare vertex ID with input position;
GPU readback independently verifies 18 integer samples and 28 instance samples.
Replacing translated vertex ID with constant zero deliberately fails the pixel
check. Restoring production translation passes. Legacy GL, EGL and renderbuffer
GPU regressions pass too. Exact runs/hashes are in verification.json under
`es300_shader_translation`.

Reproduce with the usual CMake targets `shader_probe`, `integer_vertex_probe`,
`gl_probe`, `egl_probe`, `renderbuffer_probe` and the corresponding
`ports/orbis/run-emulator.py --probe NAME` invocation. Run emulators serially.
MCP cannot attach to these standalone native probes, so the bounded native
runner and GPU readback supply the evidence. No client disassembly was needed.

The real client was not rerun for this increment: its previously verified GLES3
capability gate is unchanged. This is shader/driver fixture evidence in shadPS4,
not a Roblox image or physical PS4 result. Remaining work is tracked in
`GLES3_GATE.md`.
