# Vertex array objects and retained buffers

Four GLES3 entry points now have native implementations: `glGenVertexArrays`,
`glBindVertexArray`, `glDeleteVertexArrays`, `glIsVertexArray`.
`glGetIntegerv(GL_VERTEX_ARRAY_BINDING)` returns the current binding.

VAOs retain enabled attributes, captured buffer objects, component counts,
integer/float formats, strides, offsets, divisors and the element-buffer binding.
Array zero remains the default array. Generated names become objects on first
bind. Binding an ungenerated/deleted name fails without changing state; deleting
the current object restores array zero. There are 128 named arrays plus zero.
Allocation validates capacity before writing any caller output.

Current float/integer generic values and the global ARRAY_BUFFER binding remain
context state when switching arrays. This prevents disabled attributes from
unexpectedly reverting when another VAO is selected.

Deleted buffer names disappear from public lookup immediately. Inactive VAOs
retain stable pointers to the old object, so explicitly reusing the same numeric
name cannot redirect their data. Deletion detaches references in the bound VAO;
other arrays keep their references. Orphaned storage is collected on array
switch/deletion, immediate deletion if unreferenced, or context teardown. Draw
snapshots already own uploaded bytes independently of these CPU buffer records.
The legacy temporary-attribute paths keep their existing save/restore behavior.

This follows the [Khronos object deletion rules](https://wikis.khronos.org/opengl/OpenGL_Object#Deletion_unbinding)
and [VAO specification](https://registry.khronos.org/OpenGL/extensions/OES/OES_vertex_array_object.txt).
The implementation is new PS4GL state/lifetime code over the previously reused
native driver. No sibling checkout, donor archive or proprietary input changed.

## Verification

`integer_vertex_probe` retains the ES300/integer/instancing GPU cases and adds
seven VAO readbacks. Two arrays alternate between int and short formats, distinct
component counts, stride/offset, divisor and index-buffer contents. Green/red/blue
pixels distinguish correct data, alternate data and degenerate geometry. The
probe deletes inactive-array vertex/index buffers, reuses their names, draws
from the retained objects, modifies a retained element buffer via its binding,
and checks global constants, invalid binds, generated/created state, bound-array
deletion, current-buffer detachment and final orphan collection.

A temporary mutation replacing object pointers with buffer-name lookup fails
at the retained-buffer pixel test. Restored production passes. The initial
fixture incorrectly called internal asynchronous readback; it was corrected to
use the exported bridge function that synchronizes GPU readback. That failed
run is not counted as renderer proof.

Exact runs and binary/log hashes are in verification.json `vertex_array_objects`.
MCP cannot attach to standalone native probes; the bounded shadPS4 runner and
independent GPU readbacks are used. Legacy GL, EGL and renderbuffer probes must
continue passing. Host tests and release/workspace builds are recorded separately.

This is not GLES3 conformance, Roblox rendering or physical PS4 evidence. Shared
contexts, remaining vertex queries, additional formats and the broader GLES3
API remain incomplete. Version strings are unchanged. The real client's last
verified GLES3 capability refusal remains unresolved; it was not rerun merely
for four new entry points. See `GLES3_GATE.md` for remaining work.
