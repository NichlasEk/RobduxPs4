# CPU direct-memory policy

The native arena, native large-allocation backing and guest anonymous direct
mapping adapter use `ORBIS_KERNEL_WB_ONION`. Their previous literal memory type
3 is `WC_GARLIC`, which penalises CPU reads. Graphics allocations retain their
existing policy. CPU permissions, zero filling, ownership and unmap behaviour
are unchanged.

On physical PS4, a synthetic comparison read identical 1 MiB buffers through
CRC twice per trial, in WB/WC/WC/WB order. The four elapsed times were 4544,
50035, 50089 and 4533 microseconds. Checksums agreed and every temporary mapping
was unmapped and released successfully. Subsequent application launches repeated
the approximately 11x difference. The emulator showed no comparable difference.

Changing only the native allocator paths in 0.71 was insufficient: the user
still found the menu slow. The enabled guest anonymous mapping path also needed
the cached type. With that change in 0.72, the initial graphics interval fell
from 233.280 s to 27.459 s, and 14 further images arrived over 7.590 s. Cache
warmth differed between these runs; these are observed timings, not a controlled
universal speedup factor. Heap diagnostics remained enabled.

The user confirmed on 2026-11-22 that the menu was much faster and that they
entered a game on the physical console for the first time. In-game loading is
still slow and the user reports black-and-white rendering; texture correctness
and sustained gameplay performance are not accepted as fixed.

Native build, shared file-mapping and direct-backing ownership tests passed.
The exact 0.72 package was extracted and all 630 payload files verified, then
uploaded, installed and fully read back from the console. An isolated emulator
retry reached graphics and exited cleanly; an earlier attempt failed in launcher
paint/present before guest mapping activation, with its cause still unresolved.

The private hardware-tested package is `Robdux-Cached-Guest-Heap-0.72.pkg`,
524288000 bytes, SHA256
`8baf2ec39ccb94e350b728c22e7af47ef306e394da73323b5b7d1a3c6c01108b`.
Preserve that exact artifact. It also contains ongoing session, graphics-cache
and profiling work; this commit isolates the three CPU backing-policy changes
and does not claim that a build of this commit reproduces the entire package.
