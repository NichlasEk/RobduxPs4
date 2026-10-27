# Bounded buffer copies

`glCopyBufferSubData` now copies between the supported array, element, uniform,
copy-read and copy-write buffer targets. The two copy bindings belong to the
context, survive VAO switches, and are cleared when their object is deleted or
buffers are destroyed. Copy calls do not rebind array, element or uniform state.

Copies modify the existing CPU-owned buffer store. Draws still capture immutable
native vertex/index/uniform snapshots, so copying or deleting a buffer after a
draw does not change that submitted draw. This is a synchronous CPU copy, not a
claim of native GPU DMA or measured copy acceleration.

Both ranges are validated without signed addition overflow before any bytes are
written. Overlapping half-open intervals on the same object return
`GL_INVALID_VALUE`, even when addressed through different targets. Disjoint
self-copies and zero-byte copies at valid end offsets work. Missing bindings,
unsupported targets, negative parameters and out-of-range accesses fail honestly.
Semantics follow the supported subset of the Khronos GLES3 reference:
https://github.com/KhronosGroup/OpenGL-Refpages/blob/main/es3.0/glCopyBufferSubData.xml

`glBufferData` accepts all nine DRAW/READ/COPY usage hints. These are recorded
hints; they do not change storage allocation. `glGetBufferParameteri64v` reports
size and usage for supported targets without narrowing. Allocations remain bounded
by `PS4GL_MAX_BUFFER_BYTES`; this does not add multi-gigabyte buffer allocation.
Mapping is now supported on the existing targets; see `BUFFER_MAPPING.md`. Copies
involving mapped objects are rejected. Pixel pack/unpack and transform-feedback
buffers remain unsupported.

## Verification

The standalone `integer_vertex_probe` resolves both new entry points through the
provider and copies unaligned source slices into separate vertex, element and
uniform buffers. The copied positions/indices/tint produce green pixels. A red
copy after drawing preserves the old green readback, then appears red in the next
draw. A disjoint self-copy restores green; deleting source and destination after
drawing preserves the final green readback and clears the copy bindings.

Additional checks cover all nine usage hints and 64-bit size/usage queries, VAO
binding independence, negative and INT64_MAX offsets/sizes, valid zero-byte end
copies, source/destination overruns, overlap in both directions through aliases,
same-range overlap, unsupported targets and missing objects. Rejected operations
preserve all destination bytes; canaries between valid copied regions remain
unchanged after drawing.

Cordial MCP cannot attach to this standalone native Orbis fixture. The bounded
emulator runner and synchronized guest readback supply the GPU evidence. Exact
runs are in `verification.json` under `buffer_copies`. These synthetic images do
not demonstrate Roblox rendering, GLES3 conformance or physical PS4 execution.
