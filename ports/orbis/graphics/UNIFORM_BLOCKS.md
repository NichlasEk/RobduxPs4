# Bounded std140 uniform buffers

The native path now accepts explicit ES300 `layout(std140) uniform` blocks
containing float/int/uint scalars, float/signed/unsigned vectors (2..4 components),
column-major `mat4`, and fixed numeric arrays of those types. Member precision
qualifiers are accepted.
Blocks can have an instance name. Matching blocks across shader stages must
have identical member names, types and array lengths. Six distinct blocks per
program, sixteen members per block, arrays up to 128 elements, eight GL binding
points and 8192 bytes per block are bounded implementation limits. These limits
and the supported types are **not full GLES3 conformance**.

The original compiler validates ES syntax. Translation assigns private Vulkan
bindings 10..15 after the existing default-uniform and sampler bindings. SPIR-V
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
are supported. Member-index/type/offset/stride queries are now available for the supported
shader subset; see `UNIFORM_REFLECTION.md` for the public index mapping and limits.

Shared/packed/row-major layouts, nested structures, block arrays, boolean members
and other matrix sizes remain unsupported. Shader/link errors expose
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

## Scalar/vector extension and emulator comparison fix

The extended probe packs 13 mixed members in a 192-byte std140 block. CPU bytes
use independently specified offsets, including a scalar at byte 12 after vec3,
ivec2/uvec2 alignment, 16-byte scalar/vec2 array strides, and signed/unsigned
3- and 4-component vectors. Padding is poisoned. Values include INT_MIN,
INT_MAX, UINT_MAX and integers beyond exact float precision. Baseline and restored
GPU reads are green; 32 separate one-bit data mutations each produce red.
A host link test also rejects an otherwise identical block with signedness changed.

This exposed a test-emulator defect: unsigned SOPK immediate comparisons sign
extended 0xffff to 0xffffffff. A diagnostic shader read the actual uniform as
bytes 255,255,0,0 while equality against 65535 failed. The correction zero-extends
unsigned immediates and retains signed behavior, matching the
[AMD Sea Islands ISA](https://www.amd.com/content/dam/amd/en/documents/radeon-tech-docs/instruction-set-architectures/sea-islands-instruction-set-architecture_0.pdf).
The **same guest binary hash** fails with the old emulator and passes all 34
mixed-type readbacks with the corrected emulator. This is emulator proof, not
physical-console proof. The correction is separately pushed to
[NichlasEk/shadPS4](https://github.com/NichlasEk/shadPS4/commit/f46f75a6), branch
`fix/unsigned-sopk-immediate`. Its newer main base was not independently rebuilt;
the identical source fix was built/tested in the existing e3ce810 verifier.
See `../emulator/unsigned-sopk-e3ce810.patch` and verification.json
`uniform_scalar_vector_types` for hashes and exact run evidence.

## Combined block limit during client startup (2026-10-30)

The remaining program-45 link failure in run-5lhvupx2 was reproduced from
private diagnostic inputs captured in run-y77eky68. The pair declares three
vertex blocks and two different fragment blocks: five combined slots exceed
the former limit of four. Replay run-hmvdza2k fails before this correction;
final six-slot replay run-174g20bp passes. No shader source is committed.

The parser, translator and runtime now share PS4GL_MAX_UNIFORM_BLOCKS=6 in
ps4gl-bindings.h. This also sizes reflection, descriptors and per-draw storage.
Six fits the donor's existing binding-number guard (<16) with UBO bindings
10..15. An eight-slot experiment linked the supplied pair but failed the
independent eight-block GPU fixture at descriptor-layout creation
(run-ss49di33); it is not the final implementation and no donor limit was bypassed.

The final independent fixture uses three distinct blocks per stage. Mutating
each vertex block moves the triangle off the sampled pixel; mutating each
fragment block changes red to the expected red/green mixture. Restoring each
block restores red. All thirteen pixel checks and the entire native graphics
suite pass in run-2secr88n with zero VUIDs/validation errors. The original
four-slot implementation fails the earlier independent eight-block control
(run-6engejes). All 85 host tests pass on the final six-slot implementation.

Real-client run-86iivnqs reaches Home, details and Play; all 81 recorded program
links succeed. Nevertheless Worker A/B's known PC0x20371e503/read0x11600 fault
recurs after start count 1. Removing the observed shader-link failure does not
resolve that crash. No world rendering or physical-PS4 acceptance is claimed.

GL diagnostics now retain bounded, private link-failure inputs (0600, maximum
256 KiB/source and 16 MiB aggregate), because the original context may already
be destroyed when a crash dump is captured. Partial files are removed. Like
failed compile captures, these artifacts stay in ignored local run directories.
The standalone Orbis probes have no Cordial MCP endpoint; verification uses the
existing runner and native controller. Evidence is in build/six-ubo-*.log,
build/link-interface-*.log and the named runs.
