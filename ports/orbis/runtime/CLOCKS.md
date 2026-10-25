# Android clocks and relative sleep

The base libc provider exports clock_gettime, clock_getres, gettimeofday, clock
and nanosleep. Android x86-64 timespec/timeval and clock_t layouts are statically
checked. Every call preserves native errno and translates errors to the guest.
Clock/sleep failures leave output untouched, except the remaining interval on
an interrupted sleep. Invalid negative seconds/nanoseconds are rejected before
calling the native backend, and intervals exceeding the signed 64-bit nanosecond
range return Android EOVERFLOW rather than overflowing the native conversion.

| Android clock | ID | Native Orbis ID |
| --- | --- | --- |
| Realtime | 0 | 0 |
| Monotonic | 1 | 4 |
| Process CPU | 2 | 2 (CLOCK_PROF) |
| Thread CPU | 3 | 14 |
| Realtime coarse | 5 | 10 |
| Monotonic coarse | 6 | 12 |

The SDK time.h uses Linux-like IDs and cannot be forwarded unchanged. Raw,
suspend-aware, alarm, TAI and dynamic clocks are not implemented; unsupported
IDs return Android EINVAL rather than impersonating a supported clock. No clock
setting or suspend/resume behaviour is claimed. clock_getres queries the actual
backend even with a null output, so support/resolution is not fabricated.
clock returns process CPU microseconds, with an overflow check, rather than
elapsed time. gettimeofday obtains realtime and actual native timezone fields;
it does not rely on the SDK wrapper that ignores its timezone argument.

Orbis CLOCK_PROF semantics are **INFERRED for physical hardware** from the
[FreeBSD 9 kernel contract](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/kern_time.c)
and the public emulator ABI: it counts user plus kernel CPU time. Orbis 15
PROCTIME is elapsed process time and is deliberately not used. Physical-console
clock accuracy/resolution remains unverified.

## Independent emulator correction

The Linux emulator previously implemented CLOCK_PROF using system rusage only.
The first NDK run observed process CPU growth below its worker's CPU growth and
failed. The cumulative patch now uses host CLOCK_PROCESS_CPUTIME_ID, including
user and kernel time. Its resolution and thread CPU resolution come from real
host clock_getres; unknown resolution IDs return EINVAL instead of aborting.
Windows CPU-clock behaviour is not changed or verified. The prepatch executable
is retained as build/emulator-fd-build/shadps4-before-clocks.

## Evidence

The NDK fixture checks realtime/coarse reads, layouts and canaries, unsupported
IDs, errors/errno, nullable getres/timeofday outputs, zero sleep, malformed and
oversized intervals, preservation of remainder on success, and actual waiting.
A worker spends at least 80 ms of measured thread CPU while the main thread
sleeps. Process CPU must include that worker; main-thread CPU must remain small.
clock's microsecond result is bracketed by process CPU samples. A monotonic
pthread condition-variable deadline must genuinely wait before ETIMEDOUT.

The native harness independently brackets wall time using the native wall API,
checks timezone and elapsed time, and checks native invalid-resolution errors.
Null clock/sleep input errors are verified directly at the provider boundary.
On the host only, actual SIGUSR1 delivery interrupts Android nanosleep and checks
EINTR plus a positive remaining interval. Native guest signal delivery and
physical interruption are not established. Repeated probes test timing stability;
substituting thread CPU for monotonic makes the sleep test fail. The final native
artifact also fails on the prepatch emulator. Reports/hashes are in
verification.json; no Roblox constructor, login or gameplay proof is implied.
