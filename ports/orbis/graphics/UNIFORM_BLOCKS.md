# Bounded std140 uniform buffers

The native path now accepts explicit ES300 `layout(std140) uniform` blocks
containing `vec4`, column-major `mat4`, and fixed numeric arrays of those types.
Blocks can have an instance name. Matching blocks across shader stages must
have identical member names, types and array lengths. Four distinct blocks per
program, sixteen members per block, arrays up to 128 elements, eight GL binding
points and 8192 bytes per block are bounded implementation limits. These limits
and the supported types are **not full GLES3 conformance**.

The original compiler validates ES syntax. Translation assigns private Vulkan
bindings 10..13 after the existing default-uniform and sampler bindings. SPIR-V
reflection validates offsets, types, strides and total sizes, and merges named
blocks by identity across stages. The existing native Vulkan uniform-buffer
descriptors and per-draw upload allocator are reused; no donor driver changed.

New entry points:

- `glBindBufferBase`, `glBindBufferRange`, `glGetIntegeri_v` and
  `glGetInteger64i_v` for UNIFORM_BUFFER.
- `glGetUniformBlockIndex`, `glUniformBlockBinding`.
- `glGetActiveUniformBlockiv`, `glGetActiveUniformBlockName`.

`glBindBuffer`/Data/SubData/parameter queries now accept UNIFORM_BUFFER. Indexed
binds also set the generic binding. Base bindings track the current store size;
range binds retain their offset/size. Offsets must be multiples of 256. Draws
reject missing, undersized or out-of-store ranges before reading their data.
Buffer deletion clears generic and indexed uniform bindings. Each draw copies
block bytes into immutable upload storage, so later data changes or rebinding
cannot change already recorded commands. Ordinary uniforms coexist and block
members are excluded from `glGetUniformLocation` and ordinary uniform writes.
Block size/name/binding/stage queries and program block-count/name-length queries
are supported. Full member-index/offset reflection APIs
are still missing; applications requiring those need further work.

Shared/packed/row-major layouts, nested structures, block arrays, scalar/integer
members, and other matrix sizes remain unsupported. Shader/link errors expose
those limits instead of manufacturing layouts. Existing live-program relinking
restrictions remain. Version strings are unchanged. The last verified Roblox
GLES3 capability gate remains unresolved, and no new real-client run or physical
PS4 result is implied.

Semantics were checked against the [OpenGL ES 3.0.6 specification](https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf),
sections 2.10.1.1, 2.12.6.5 and 6.1.9. In particular Base size queries return
the zero sentinel; Range size/offset queries preserve the specified values.

## Verification

Host/native shader probes compile a shared matrix/array block and reject array
length/type mismatches, shared layout, row-major and unsupported vec3 members.
Six emitted legacy/ES300/UBO modules pass SPIR-V Vulkan1.0 validation.

`integer_vertex_probe` adds a two-stage Params block (mat4 plus vec4 array), a
fragment Shade block and an ordinary bias uniform. Reflection checks 96-byte
layout, distinct block indices, both stage references, default binding and
truncated-name behavior. GPU red/green checks distinguish range offset 256 from
zero. BufferSubData before readback must leave the first draw red, and turn the
next draw green. Too-small ranges/stores and deleted bindings refuse draws;
Base binding sees a later BufferData resize. Misaligned Range binding fails
without replacing the previous state. An 8-GiB offset is returned exactly by
the 64-bit query, clamped by the 32-bit query, and rejected at draw time.

A deliberate offset-ignore mutation yields green when red is expected and
fails. Production is restored and rerun. Earlier integer/instancing/VAO tests,
GL/EGL/renderbuffer regressions, host CTest and Rust workspace checks are recorded
in verification.json `uniform_buffer_blocks`, including run and binary hashes.
MCP cannot attach to these standalone probes, so bounded shadPS4 execution and
synchronized GPU readback are the observation route. No client disassembly was
needed. This is fixture evidence, not a Roblox image.

The first parallel Rust workspace run failed in a pre-existing Deno writer test
with `deno is not on PATH`. Sandbox tests mutate process-global PATH. The writer
test passed alone; the full workspace passed with `--test-threads=1`. This is
consistent with an environment race, not proof that the unrelated issue is fixed.
No plugin source changed; both failure and serial result are retained locally.
