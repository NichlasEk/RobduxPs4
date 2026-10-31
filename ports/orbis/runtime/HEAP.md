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

Historical bring-up result (not current client status; see HANDOFF.md):
The client could not start or expose MCP before relocation completed, so these
fixtures were necessary. It reached missing msync; constructors/JNI_OnLoad
have not run. Concurrency tests are not a performance or long-run stability
measurement. Physical PS4 behaviour and actual gameplay remain unverified.


## 2026-10-31: identify the actual allocation path

A bounded ownership-node cache was tested, then **removed from production**.
Its host A/B reduced 50106 native allocations to 6010 (44096 reuses, 64 KiB
retained) and passed ASan/UBSan, overflow, rehash, extraction and four workers.
Native numbers_probe run-0gfyvnc_ passed the Bionic heap semantics fixture:
260 requests, 258 reuses. This proved the candidate, not its relevance.

Real-client run-xocs3t3c completed 300 seconds and rendered horse-game 3D:
exit 0, cleanup true, 583 presentations, 17045 polls. Crucially, its cache
reported **zero requests**. There were no owned allocations through this guest
heap in that run; this does not say no foreign-pointer frees occurred. The
unused optimization and its dedicated test were removed, with the local
experiment retained only under ignored build/. A simple owned-insertion/live
counter remains as a negative control against misattributing future profiles.

The initial 87-test candidate suite had one transient file_times line38 failure
(current-time bounds); five focused repetitions and a complete rerun passed.
The final tree restores the original 86-test set. No time API change was made.

Standalone native profiling is opt-in via --client-native-allocation-profile.
Link-time wrappers in our executable pass malloc/new through unchanged, sampling
one in 256 calls per family during the bounded observation. Only native-image
callsite addresses are emitted, with counts and requested sizes; no allocation
pointers, payloads or engine callsites are logged. malloc and new counts overlap
and must not be summed as unique allocations. The fixed table is allocation-free;
its snapshot is approximate with concurrent in-flight calls. Profiling overhead
and sampling aliasing preclude treating this run as a frame benchmark. Resolve
sites only against the exact preserved native ELF, checking its text range.

Sober corpus is unavailable locally. No proprietary engine introspection was
used. Orbis standalone has no MCP endpoint; existing run-emulator.py and
control-client.py are used. Saved private session stays outside Git.
Gameplay movement tests remain deferred by user request.

The subsequent profile resolves the dominant C++ allocation sites to
looper.cpp, not heap.cpp. See LOOPER.md for the implemented stack-snapshot fix.
Use llvm-addr2line -i: the first inline function alone is __libcpp_allocate and
hides the actionable owning callsite. This was resolved from our own ELF only.
