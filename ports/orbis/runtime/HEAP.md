# Guest heap and Android mallinfo

The SDK allocator has no usable mallinfo export. Guest malloc, calloc, realloc,
free and malloc_usable_size therefore share a separate dlmalloc 2.8.6 mspace.
mallinfo returns its actual ten size_t fields (80 bytes on x86-64), including
live allocation, free space and footprint statistics. It returns zero only
before this heap exists. Bridge-owned allocations and ownership bookkeeping
use the native allocator and are excluded; this is not total process memory.

The unmodified permissively licensed upstream source and hash are recorded in
../third_party/dlmalloc/README.md. ONLY_MSPACES is enabled, MORECORE and MREMAP
are disabled, and native pages are 16 KiB. A mutex protects both mspace calls
and the native ownership set. There is no global SDK malloc replacement.

Pointers absent from the set stay with the native allocator, allowing existing
bridge-returned strings/buffers to be freed or reallocated. This assumes a valid
pointer supplied by one of these two allocators; arbitrary pointers remain
undefined behaviour. Newly returned realloc pointers reuse the existing registry
node, so allocation failure in bookkeeping cannot destroy the original block.
Failed allocation sets Android ENOMEM; overflow is rejected, native errno is
preserved, free(NULL) is harmless and realloc(p,0) frees p and returns NULL.
No aligned-allocation entry points are added in this increment.

Independent NDK fixtures run through the real Bionic loader. They verify the
80-byte return ABI/canaries, live statistics increasing/decreasing, calloc zero
fill and overflow, failed realloc retaining data, growing realloc, SDK-owned
pointer fallback, and four workers doing 64 allocation/reallocation rounds each.
The zero-statistics negative control fails at line 76. All 69 host tests pass;
final shadPS4 reports and exact artifact hashes are in verification.json.

The client cannot start or expose MCP before relocation completes, so these
fixtures are necessary. It now reaches missing msync; constructors/JNI_OnLoad
have not run. Concurrency tests are not a performance or long-run stability
measurement. Physical PS4 behaviour and actual gameplay remain unverified.
