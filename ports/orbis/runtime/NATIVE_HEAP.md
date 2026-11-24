# Native libc arena backing

## Native quarantine checks during shader loading (2026-11-22)

The physical 0.54 failure without heap diagnostics was in malloc with damaged
metadata; it did not identify the writer. Later packages added separate native
allocator serialisation. Keep that mechanism distinct from the optional
redzones, freed-memory poisoning and bounded quarantine in `native_heap_guard.c`.
Weekend packages retain the diagnostic marker while stability is investigated.

On physical 0.62, 15 short debugger snapshots during shaders 598 through 619
found the shader worker in `evict` ten times and `check` once. These are paused
thread observations, not exact CPU percentages. An earlier asynchronous table
snapshot had 15,466 allocated/quarantined entries, mean lookup depth 1.04 and
maximum four; that sample does not support long hash chains as the bottleneck.

`changed_byte` compares unchanged regions eight bytes at a time, falling back
to byte comparisons within a differing word. It still checks every byte and
reports the first changed offset. Prefix/suffix ordering, poison fills,
quarantine size/lifetime, ownership and allocator locks are unchanged. memcpy
loads avoid alignment/aliasing assumptions and never extend beyond the region.
The host fixture checks every corruption position and short tail up to 97 bytes
against an inaccessible following page, plus the existing concurrency, bounds,
double-free, realloc-after-free and write-after-free controls.

The local 256 MiB host scan fixture measured 107.126 ms for the old scalar loop
and 15.488 ms for the word scan. This is not a PS4 startup speedup measurement.
The 0.64 native build, 23 targeted host tests, 628-file package extraction and
isolated emulator startup passed. Physical comparison is recorded separately
in HANDOFF.md and ignored `build/guard-fast-064-physical/`.

## Arena backing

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

## CPU cache policy (0.71 candidate)

The arena and native large-allocation backings now request
`ORBIS_KERNEL_WB_ONION`, rather than literal type 3 (`WC_GARLIC`). These are
ordinary CPU-owned malloc chunks; mappings keep their existing CPU read/write
protection and allocation lifetime. The graphics buffer allocator and guest
anonymous direct-mapping adapter are unchanged in this comparison.

An opt-in synthetic probe in 0.70 on physical PS4 read the same 1 MiB pattern
through crc32 twice per trial, in WB/WC/WC/WB order. Timings were respectively
4544, 50035, 50089, 4533 microseconds; all checksums, unmaps and releases passed.
The isolated emulator measured roughly 2 ms for either type. This establishes
an approximately 11x hardware CRC-read difference, not an 11x menu speedup.
Menu latency with the changed heap remains a separate validation gate.

Heap guards, poisoning, quarantine, allocator serialization and resource CRC
checks stay enabled. The exact 0.70 package is the same-instrumentation rollback.

0.71 did not resolve the user's menu symptom: hardware frame reports show a
233.280 s first interval followed by 20.170 s and 29.347 s between images;
the user still found it slow. These runs have different warmed cache state, so
the first-frame difference from 0.69 is not a controlled heap-only speedup.

0.72 additionally changes the enabled guest anonymous direct-mapping path in
`mapping.cpp` to WB_ONION. This path handles CPU-only anonymous, non-executable
mappings of at least 64 KiB. Permissions, zero-fill, MAP_FIXED handling, backing
ownership, partial unmap and remap policy remain unchanged. GPU-specific buffer
allocations still use their existing memory type. This completes the same
CPU-cache policy correction for the separate guest allocator; hardware menu
performance is still pending validation at this checkpoint.


Physical 0.72 reached its first graphics frame interval in 27.459 s, followed
by 14 further images over 7.590 s. In a later 61-frame capture, intervals after
the first had median 1.001 s and maximum 3.353 s. The input counter stayed at
one, so this is startup/idle evidence, not an interactive FPS measurement.
The large earlier pauses improved substantially in this run; cache warmth and
repeatability still limit an exact causal speedup claim. Physical interactive
navigation and gameplay remain separate acceptance gates.
