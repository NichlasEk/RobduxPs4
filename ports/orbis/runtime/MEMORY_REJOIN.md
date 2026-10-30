# JNI dispatch references and large native allocations

The visible run-yvt58pk5 reached a real Join Error 524 dialog. On the next game
attempt its flexible pool exhausted (32 KiB free, 1600 KiB requested) and the
loader aborted allocating a LoadTask page. That allocator was the victim, not
proof that the loader owned all exhausted memory.

Two independent corrections:

* Virtual JNI dispatch called GetObjectClass without deleting the temporary
  local reference. A bounded test of 4096 PCM calls grew the frame from 15 to
  4111 references before the fix. A build-only overlay now deletes that temporary
  ref after acquiring the shared Class. Caller refs and callback return values
  remain owned normally; no blanket frame clear or submodule mutation.
  Native run-uaghj9bv: mono and stereo both retain 6 -> 6 references while
  checking each PCM output. Host suite: 86 pass. Run-6u05zff3 still exhausted
  flexible memory with only this correction, so the leak was not the sole cause.
* The pinned SDK musl malloc uses __mmap for large chunks independently of
  __expand_heap. Arena backing already used direct memory, but these allocations
  still consumed flexible memory. Client-only linker wrapping now supplies direct
  backing for anonymous private RW mappings >=128 KiB, no fixed address/file.
  Its 4096-entry allocation-free registry tracks real mapped sizes and physical
  ownership. Full unmap releases mapping and physical backing; calloc pages are
  explicitly zeroed. Direct mremap refuses without touching the old mapping;
  the audited musl realloc fallback allocates/copies/frees normally. File and
  fixed mappings retain the original implementation. This does not increase or
  disable any emulator/console memory limit.

Audited SDK SHA gate is retained. Undefined symbol inventory: malloc.lo and
expand_heap.lo use __mmap (the latter is already overridden), __map_file.lo uses
file mappings and is excluded by the predicate. Only malloc.lo uses __mremap.
Native run-qvwk3c9r passes existing 512 MiB arena cycles plus two 512 MiB large
allocation cycles, zero checks, page data readback, growing/shrinking realloc,
and live large direct backing returning to zero on every cycle.

Standalone Orbis has no Cordial MCP endpoint. Tests use its existing native
probe runner and explicit platform control boundary. No account data, engine
patching, or compositor input is involved. Emulator evidence is not physical
PS4 or gameplay proof.

The combined JNI/large-native correction still exhausted flexible memory in
run-jjx732d7. The next isolated fault was guest madvise: DONTNEED/FREE remapped
owned anonymous pages via MAP_FIXED, converting direct backing to flexible.
Native control run-w4xjk0d2 fails the new backing-retention assertion after a
single discard; fixed run-hhlegvar passes the full suite. Fully direct ranges
now zero DONTNEED in place, temporarily enabling CPU RW only when needed and
restoring permissions. FREE may retain data until pressure and now does so.
Neither operation migrates direct backing into flexible memory; it remains
allocated until munmap. Mixed/flexible ranges retain their prior implementation.
Host tests additionally compare coverage against an independent page inventory.
This uses more retained direct memory after discard, which is tracked and
released normally on unmap; it does not claim physical reclamation at madvise.

Combined client run-pdgiffba: three independent Play attempts in one process
(Steal An Egg, Zoo Tycoon, Spot and Mark), each rendering Join Error 524 and
successfully returning Home through Leave. Fresh frame captures confirmed every
return, including after the third attempt. FMOD opens successfully three times.
Observed counters: zero flexible OOM messages, zero access violations, zero
uncaught termination messages, zero Vulkan VUID messages. This reproduces the
previous failing game-switch sequence without its memory crash. All three joins
are denied: authentication/authorization failure 524 remains a separate blocker,
and no world/gameplay is claimed. All 86 host tests pass after the final changes.
