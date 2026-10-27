# Linux futex and secure-random system calls

Linux x86-64 syscall 202 now routes to process-local address wait queues.
WAIT/WAKE and WAIT_BITSET/WAKE_BITSET preserve compare-and-enqueue atomicity,
address isolation, exact wake counts, bit masks, relative monotonic deadlines
and absolute monotonic/realtime deadlines. Spurious wakes are rechecked.
Unknown operations (including PI/requeue), bad masks/alignment and bad deadlines
return errors. There is no cross-process futex or signal/EINTR integration.

Native timed waits call the SDK POSIX ABI directly. The installed libc++ treats
native ETIMEDOUT=60 as an unexpected failure and terminates. The 20ms native
timeout fixture exposed this in `run-t87375_t`; `run-a2cz9486` passes after the
fix. Native waits recheck the requested clock in slices of at most one second,
following the existing codec adapter. Host errno is preserved separately from
Android errno. This does not test wall-clock jumps during a native timed wait.

Host/native tests cover races between enqueue and wake, two waiters/exact count,
bitsets/addresses, mismatch/invalid arguments, expired deadlines, real elapsed
20ms timeout and variadic syscall dispatch. A temporary off-by-one wake limit
fails the host test; production source is restored. No busy-loop success stub.

Linux x86-64 syscall 318 now uses the existing real system entropy source:
sceRandomGetRandomNumber on Orbis, getentropy on the host, in <=64-byte chunks.
It preserves errno on success, supports zero length, bounds the signed result,
rejects unknown flag bits and NULL output for nonzero length, and returns errors
or a completed partial byte count on backend failure. GRND_NONBLOCK/GRND_RANDOM
use the same native secure source; Orbis exposes no separate entropy pool.
arc4random_buf keeps its fatal failure contract. Controlled-backend tests verify
bytes, chunk counts, buffer canaries, all accepted flags and failure; real-source
samples are also checked. These are not measurements of cryptographic quality
on a physical PS4.

MCP has no attachment point before this native startup/control surface. The
native fixtures and parent-launched GDB traces are necessary diagnostics. No
ptrace policy was changed and no client binary disassembly was needed.
