# Constant vertex setters and ranged indexed draws

The provider now exports `glVertexAttrib1f`, `glVertexAttrib1fv`,
`glVertexAttrib2f`, `glVertexAttrib3f`, `glVertexAttrib4f` and
`glDrawRangeElements` through both dispatch tables.

The float setters reuse the existing generic-attribute store and packing path.
Missing components are `(0,0,0,1)` as applicable. Values persist across VAO
switches because current generic constants belong to the context. Invalid
attribute indices and null vector pointers are rejected before mutation.

Ranged drawing supports the existing triangle-list and triangle-strip pipeline,
with unsigned byte, short and int indices in an element buffer. It checks
start/end ordering, negative counts, index type, buffer bounds, mapped index
storage and actual indices before submitting the draw. The ordinary draw path
then checks vertex/uniform storage and snapshots the input data. Client-memory
indices and other primitive modes remain unsupported; no primitive-restart
support is added. Out-of-declared-range indices produce INVALID_OPERATION as a
local defensive policy; GLES does not require this particular error for that
invalid input.

The range is not used to allocate `end-start+1` vertices or rebase indices.
Only actual referenced indices determine the existing dense-prefix upload;
`gl_VertexID` retains the original indices. A broad range ending at UINT_MAX
therefore does not cause integer wraparound or an oversized allocation. Sparse
high actual indices still inherit the dense-prefix memory/capacity limits; this
is not a range-based upload optimisation. Range-performance-limit queries are
not added here.

Reference semantics:
[Khronos VertexAttrib](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glVertexAttrib.xml),
[Khronos DrawRangeElements](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/es3.0/glDrawRangeElements.xml).

## Verification

The integer/vertex GPU fixture exercises all five setters with negative and
fractional components, missing-component defaults, VAO switching, all three
index widths and both supported primitive modes. Indices start at a nonzero
buffer offset and reference vertices 2 through 4; the shader independently
checks the attribute and vertex IDs. Correct input renders green. Deliberately
wrong constants render red, while changing constants after a submitted draw
leaves that draw green. A subsequent draw sees the changed red input.

Invalid ranges (both ordering and actual low/high indices), negative counts,
bad enum values, offset overflow, index-buffer overrun, mapped/missing element
buffers and zero-count draws leave the blue clear intact. A final valid draw
verifies recovery and preservation of the constant after invalid setter calls.
Both normal and integer varying-control modes pass, alongside separate GL, EGL
and renderbuffer regression probes. Exact artifacts and required host/Rust checks
are recorded in verification.json `vertex_constants_ranges`.

Cordial MCP cannot attach to these standalone Orbis fixtures, so validation uses
the bounded runner and synchronized guest readback. No capability strings were
raised, no real client rerun was made, and no Roblox frame, physical PS4 result or
GLES3 conformance is claimed. The inventory now maps 179 of 246 core names, with
67 missing; this is name coverage, not a measure of semantic completeness.
