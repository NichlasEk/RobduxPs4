# Process replacement boundary and scheduler queries

The official client imports execv and execve. Bionic execv normally calls execve
with environ (vendored libc/bionic/exec.cpp). This port has no Android executable
interpreter/process-replacement backend, and its existing fork and system paths
already report unsupported operation. Both exec exports now fail with -1 and
Android ENOSYS on host and Orbis while preserving native errno. They do not
resolve a path, read/modify argument/environment vectors, invoke atfork handlers,
run finalizers or attempt native host/PS4 exec. A native exec would not recreate
the loaded Android runtime. Uniform ENOSYS, including empty/null paths, is an
explicit missing backend, not complete exec error-precedence compatibility.

The NDK finalizer fixtures verify unchanged argument/environment buffers and
pointer arrays, unchanged PID and callback counts, and native/guest errno.
Returning fabricated success fails the first exec assertion at line 116. The
normal unavailable backend is restored for final tests. Successful Android image
replacement remains outstanding if an actual client path requires it.

sched_getscheduler and sched_getparam now query the real native current thread.
Android target zero and explicit native current TID are accepted on Orbis;
other TIDs return ENOTSUP until safe handle lookup exists. Native FIFO/OTHER/RR
policy IDs map to Android FIFO/OTHER/RR. A policy ID can be translated without
pretending its native priority is an Android number. Parameter queries only map
OTHER to static priority zero; real-time/unknown native policies return ENOTSUP
with output unchanged. Null parameter returns EFAULT, negative target EINVAL.
Host builds use actual Linux queries with temporary output storage. Guest/native
errno are isolated on both paths.

The NDK scheduler fixture reads the initial native FIFO policy (host OTHER),
observes unsupported native real-time priority without output mutation, then
uses the previously implemented setter to switch its own worker to OTHER. Both
queries then return Android OTHER/zero for target zero/current TID. Independent
native readback and setter-call counts remain checked. Output canaries and
invalid/null cases are tested. Native RR policy translation is source-audited,
not exercised by this fixture. No real-time enforcement claim follows from
emulator attribute readback, and physical Orbis semantics remain unverified.

A fake policy 42 fails at result 36. A leaked native priority 900 fails the
Android zero check at result 44. Reports/control results and artifact/source hashes are under
verification.json exec_queries. Earlier thread-name instability remains recorded
in the scheduler_ranges increment; this work does not resolve it.

Client relocation progressed execv -> sched_getscheduler -> sched_getparam ->
uname. Constructors, JNI_OnLoad and gameplay have not run. Standalone NDK/native
probes are used because MCP cannot attach before startup. Native exec, child
waiting, file reservation and physical console qualification remain open work.
