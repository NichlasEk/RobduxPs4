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
