# Integer attributes and instancing through reused native graphics

Eight additional dispatch entries now have implementations:
`glVertexAttribIPointer`, `glVertexAttribI4i`, `glVertexAttribI4ui`,
`glVertexAttribI4iv`, `glVertexAttribI4uiv`, `glVertexAttribDivisor`,
`glDrawArraysInstanced`, and `glDrawElementsInstanced`.

This is still a bounded experimental GL adapter, not GLES3 conformance.
The advertised GL/shader versions remain unchanged. The native fixture now
uses GLSL ES 3.00 through `glShaderSource`, compile and link, followed by GPU
readback. This verifies a bounded language subset, not Roblox shaders or full
GLES3. See `ES300_TRANSLATION.md` for supported forms and explicit limits.
Vertex array objects are now implemented; see `VERTEX_ARRAYS.md`. Bounded uniform blocks
are described in `UNIFORM_BLOCKS.md`; other GLES3 APIs remain incomplete.

## Reused and newly implemented parts

The Sonic Vulkan patch supplies the relevant native patterns: integer-format
width validation, fetch rates selected by shader semantic -> attribute ->
binding, and GFX7 instance step rates of one so shader InstanceID and fetch
InstanceID agree. The original pinned ScummVM command path refused all integer
vertex formats and any instanced draw with vertex input.

`prepare-vertex-driver.py` adapts two native source files into the Robdux build
folder. CMake rebuilds those objects and replaces their members in a private
copy of the donor Vulkan archive. The donor checkout, archive and Sonic tree
are not edited. Exact source/archive/patch hashes, revision and MIT attribution
are in `vertex-driver-origin.json` and `LICENSE.vertex-driver`. Hash or expected
source-pattern changes require review before adapting a different donor.

New PS4GL implementation:

- Store integer input type and current integer constants. Widen signed/unsigned
  byte/short/int data without floating-point conversion, including unaligned
  source offsets and default components `(0,0,0,1)`.
- Reflect 32-bit signed/unsigned shader inputs and choose matching native vertex
  formats. Preserve input kinds through program import and pipeline variants.
- Validate every source range before writing a packed snapshot; range/type
  mismatch returns an error. Enabled integer arrays require integer shader inputs.
- Pack per-vertex and per-instance data in immutable per-draw snapshots. A
  divisor expands source row `instance/divisor` into native instance-rate rows.
  This favors correct existing upload ownership over zero-copy performance.
- Key pipeline variants by instance-rate mask; bind each attribute with its
  appropriate vertex/instance rate. Keep firstInstance/baseVertex restrictions.
- Pass the actual instance count to native draw commands. Indexed instancing
  accepts 8-, 16- and 32-bit indices; byte indices widen to native uint32.

Existing limits remain: eight attribute locations, triangle lists/strips,
bounded snapshot memory, one render owner, and no arbitrary context sharing.
The shader test now uses GL `gl_InstanceID` and `gl_VertexID` through the
bounded ES300 translator. GPU predicates check vertex ID against each input
position; separate instance positions check instance ID.

## Evidence and reproduction

```
cmake --build build/orbis-loader --target integer_vertex_probe -j6
python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 \
  --probe integer_vertex_probe
```

The fixture checks all six signed/unsigned storage formats, negative extremes,
UINT_MAX, 16777217 (beyond exact float integer precision), unaligned strides,
missing-component defaults, constants, output canaries and all-or-nothing
range rejection. Eighteen GPU samples distinguish correct green from deliberate
incorrect-value red. Instancing checks four independent positions and IDs,
sparse/reordered shader locations 6 and 3, divisor two versus one, all three index widths including nonzero offsets,
zero-instance no-draw and negative-count errors.

A temporary implementation mutation ignoring the divisor must fail the pixel
check; production source is restored and the positive probe rerun. Existing
NDK GL, EGL ownership/deferred-deletion and renderbuffer/depth/stencil/mipmap
GPU probes also pass. Run IDs, hashes and host results are in verification.json.
No physical-console or Roblox frame result follows from these fixtures.

MCP cannot attach to these standalone native GPU probes. The bounded emulator
runner with independent GPU readback is the required observation route.
