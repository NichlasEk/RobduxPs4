# Android scheduler yield

sched_yield now invokes the real native scheduler. Orbis uses scePthreadYield,
whose SDK declaration and pinned emulator implementation return void; the wrapper
must not interpret an unspecified return register as a POSIX status. After that
call it returns zero. The installed SDK libc sched_yield.lo is empty, so direct
libc forwarding would not supply the implementation. The host uses sched_yield
and converts failure errno to Android while retaining native errno. Success
preserves both native and guest errno.

The NDK fixture calls sched_yield 1,024 times across four guest-created threads.
The probe executable link-wraps the native yield call to count it and then calls
the real implementation. A no-op success adapter fails the native-call count.
A host-only injected EAGAIN checks failure conversion; the Orbis void backend
has no error result to inject. Direct native errno isolation is also checked.

These checks prove native forwarding and ABI/errno behavior, not scheduling
fairness, a context switch after each call, real-time priority semantics or
physical PS4 performance. The probe keeps normal scheduling policy and does not
change thread priorities or affinity. The runtime provider has no counters or
failure-injection hooks; instrumentation exists only in the probe executable.

Standalone NDK/Orbis probes are necessary because the client fails relocation
before Cordial MCP can start. See verification.json for execution evidence.


## pthread_getschedparam

The pthread provider now queries actual native thread attributes into temporary
storage before writing the Android four-byte sched_param. Host builds return
native Linux OTHER/FIFO/RR/BATCH/IDLE policies and priorities. Orbis queries
scePthreadGetschedparam with its four-byte priority record, not the SDK musl
sched_param's larger storage. Native OTHER (2) maps to Android OTHER (0) with
static priority zero. FIFO/RR and unknown native policies return ENOTSUP because
no validated priority-domain translation exists. Outputs are unchanged on those
errors. Null outputs return EINVAL and a zero thread handle returns ESRCH.
Pthread errors are returned directly without setting guest errno; native errno
is preserved. Arbitrary invalid/stale thread handles are not made fault-safe.

The NDK scheduler fixture queries the main thread and four workers, compares each
result against an independent native read, and checks output canaries and errors.
Probe-only linker wrapping verifies ten real native calls: five adapter queries
and five reference queries. It continues to verify 1,024 real yield calls. A
bogus successful query control fails with result 13 on the host. No scheduling
policy, priority or affinity is changed by this work.

The host reports OTHER/0 and the isolated emulator reports Orbis FIFO/700.
Accordingly the native guest test verifies a real query followed by ENOTSUP,
not a fabricated Linux priority. The OTHER conversion path is not exercised by
that emulator default. Emulator values are stored thread attributes; they do
not prove host scheduling enforcement, physical Orbis semantics or performance.
Live queries of other threads and races with termination are not exercised by
this fixture. The official client advances to missing nan before constructors
and JNI_OnLoad; no Roblox scheduling-query call has executed yet.
