# Bounded buffer mapping

PS4GL exports `glMapBufferRange`, `glUnmapBuffer`, `glFlushMappedBufferRange`
and `glGetBufferPointerv` for the existing array, element, uniform and copy buffer
targets. Integer/64-bit buffer queries now also expose mapped state, access flags,
map offset and map length. Pointer and range state reset on unmap.

Each mapping has a separate CPU allocation of exactly the requested length,
initially copied from the buffer. Read/write mappings expose existing bytes.
Ordinary write mappings commit on unmap; explicit-flush mappings copy only the
specified subranges, relative to the **mapping** origin. Unflushed modifications
have no promised GLES value and are not asserted by the GPU fixture. Invalidation
hints are accepted while preserving old bytes, which the API permits. Unknown
flags and invalid flag combinations are rejected.

Draws already use immutable upload snapshots and no supported buffer target is
written by the GPU. Therefore read mapping has no pending GPU store to wait for;
UNSYNCHRONIZED needs no different path here. This is CPU-backed staging, not
persistent/coherent mapping or a claim about GPU-mapped memory performance. It
adds up to one extra buffer-sized allocation per mapped object (buffer cap 16 MiB).
Pixel pack/unpack and transform-feedback targets remain unsupported.

## Lifetime and validation

Mapped vertex, index and uniform stores cannot be consumed by drawing. Subdata
updates and copies involving a mapped source/destination fail, including aliases
through different targets. Map/flush ranges are checked without overflowing
signed offset arithmetic. Nested maps, zero-length maps, bad flags and unmapping
an unmapped object return errors without replacing the live mapping.

Successful `BufferData` implicitly ends mapping and replaces storage; validation
or allocation failure preserves the prior mapping. Deletion also implicitly
unmaps, including objects still retained by an inactive VAO. Non-explicit writes
are committed before that retained object's mapping is released. Actual object
collection and context teardown free staging allocations.

These behaviors follow OpenGL ES 3.0.6 sections 2.10.3 and 6.1.9:
https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf
In particular, BufferData reinitializes mapped stores instead of rejecting them.
Section 6.1.9 allows both integer-query variants to query the listed parameters;
some older reference-page error lists incorrectly restrict their parameter sets.

## Verification

The standalone integer/vertex probe obtains the four functions from the provider
and uses mapped vertex/index stores and a UBO subrange to render. It verifies:

- Pointer/range/flag queries through aliases, their reset after unmap, existing
  bytes returned by read mappings, and ordinary read/write updates.
- A post-draw map/update/unmap preserves the old green GPU snapshot; the next
  draw is red. Explicit flushes at offsets 16 and 24 within a map starting at
  buffer offset 240 restore the tint at buffer offset 256 to green.
- Bytes outside the mapped range remain unchanged. The fixture does not rely
  on the contents of unflushed written ranges.
- Draw rejection and recovery for mapped vertex, index and uniform buffers;
  mapped copy/subdata rejection; invalid flags, negative/overflowing bounds,
  nested mapping and bad flush ranges.
- Failed reinitialization preserves the pointer; valid BufferData unmaps and
  installs replacement bytes. Deleting a mapped, initially zero-filled vertex
  buffer retained by an inactive VAO commits its new positions and permits a
  correct subsequent draw. UBO deletion preserves already recorded red pixels.

Cordial MCP cannot attach to this standalone Orbis fixture. Verification uses the
bounded emulator runner and synchronized guest readback. Exact run hashes and
results are in verification.json `buffer_mapping`. Synthetic GPU checks do not
establish Roblox rendering, GLES3 conformance or physical-console behavior.
