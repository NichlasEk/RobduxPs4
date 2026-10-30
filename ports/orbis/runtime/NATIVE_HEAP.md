# Native libc arena backing

The existing client-only __expand_heap override bounded SDK speculative growth
to 1 MiB but still used flexible memory. run-l2pb_34t exhausted that pool and
terminated with uncaught std::bad_alloc after reaching the logged-in homepage.
Earlier graphics payload migrations remain in place.

On Orbis the override now allocates/maps real direct backing with 16 KiB alignment,
CPU RW permissions and explicit zero fill. Zeroing preserves calloc's assumptions
about fresh arenas. A failed map releases physical backing; failed speculative
growth retries the actual rounded request, with overflow checks unchanged.
The host implementation retains mmap for the existing growth/failure tests.

Musl owns all chunks and uses its normal locking, malloc/free/realloc algorithms.
The audited reference src/malloc/malloc.c feeds __expand_heap into ordinary
bin chunks; free coalesces/reuses these and may madvise, but does not munmap the
arena. The separate IS_MMAPPED large-allocation path is unchanged. Arena direct
backing intentionally persists until kernel process teardown. No live arena is
released while musl may retain pointers. Native heap bytes report reserved arena
backing, not live requested malloc bytes. Existing libc.a hash gate remains.

Reference source inspected locally:
ScummVM-PS4/.tools/openorbis-musl-2023-reference/src/malloc/malloc.c.
No proprietary client disassembly or allocator replacement is involved.

Verification:
- Native run-b4i_8dzh: 8192 x 64 KiB calloc blocks (512MiB), alignment, zero checks,
  touched page/end readback, free/repeat, realloc preservation and failed
  SIZE_MAX realloc preserving old allocation. Both cycles reserve 537919488
  bytes, demonstrating reuse rather than doubling backing. Cleanup complete.
- 81/81 host tests, build/native-heap-host-tests.log.
- Standalone Orbis has no Cordial MCP endpoint; use existing emulator runner.

Update: large native malloc backing is now wrapped separately; see MEMORY_REJOIN.md.
General guest MAP_FIXED replacement still uses flexible memory. This removes an observed arena-growth pressure source,
not every possible allocation limit. Actual authenticated five-minute stability
and physical PS4 execution require separate validation.

Client startup run-try_swm4: 30-second diagnostic PASS, 160 presentations,
89128960 bytes native arena backing stable in the last observation samples;
cleanup complete. This is unauthenticated startup evidence only.
