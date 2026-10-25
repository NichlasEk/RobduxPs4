# Android rand/random family

The provider exports rand, srand, random and srandom with one synchronized,
process-global 31-word BSD generator. Android's rand/srand wrappers call
random/srandom; using the host's rand would silently choose another algorithm
on Orbis. Default startup state, reseeding, 31-bit return values and unsigned
32-bit seeds match the pinned AOSP/NetBSD source. In particular, seed zero is
not changed to one, and seeds with bit 31 set use the reference's signed
initialization semantics. All four functions preserve guest and native errno.

The implementation uses unsigned 32-bit addition for defined wraparound and
64-bit signed intermediate seed arithmetic. A small atomic lock serializes each
state update and complete reseed. There is no per-thread stream, external entropy,
allocation or native libc PRNG state. This is a deterministic PRNG for compatibility,
not a cryptographic generator. rand_r, initstate, setstate, fork-state handling and
asynchronous-signal safety are not provided by this change.

The exact public BSD reference and license are retained in third_party/bionic.
The vector generator compiles that source separately, with no-op mutex shims for
the single-threaded oracle and -fwrapv for its signed wrapping arithmetic. The
runtime does not link this oracle. Host CTest regenerates and checks the vector
file. NDK tests compare the unseeded sequence and eight seed boundaries through
both alias pairs, then compare the sorted 1,024 draws of four concurrent workers
with the serial stream from the same seed. The sorted comparison deliberately
does not assume a scheduling order. A seed-zero-to-one mutation must fail the
reference-vector check. Repeated runs exercise the shared-state lock.

Source: AOSP bionic commit 731631f300090436d7f5df80d50b6275c8c60a93,
libc/upstream-netbsd/common/lib/libc/stdlib/random.c and libc/bionic/rand.cpp.
Source hashes and execution reports are recorded in verification.json.
Standalone NDK ELF probes are necessary because client relocation still fails
before the Cordial MCP becomes available. Physical PS4 remains untested.
