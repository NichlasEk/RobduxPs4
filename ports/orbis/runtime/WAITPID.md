# Android waitpid boundary

The libc provider exports the 32-bit pid_t/status ABI. Supported option bits
are Linux WNOHANG, WUNTRACED, WCONTINUED and the clone/thread selectors. Unknown
bits, WEXITED and WNOWAIT return Android EINVAL; the latter two belong to waitid.
All failures preserve the destination. Native errno is saved and restored; guest
errno changes only on error. ECHILD now has an explicit Android error mapping.

The host path invokes real Linux waitpid. A private native status is copied only
for a positive returned PID, so WNOHANG zero never overwrites the guest buffer.
Linux's status/signal encoding matches Android's ABI. Null status is supported.
The NDK fixture is supplied only PIDs of children created by the host probe. Pipes
keep them pending for WNOHANG. It then verifies exit 42, SIGTERM termination,
null-status reaping and ECHILD after reaping, with canaries and both errno cells.
The probe closes descriptors and reaps or terminates its own child on failure.

Native Orbis waiting remains UNIMPLEMENTED. SDK waitpid calls wait4, which jumps
to libkernel _wait4. libkernel also exports waitpid, but the pinned emulator has
no implementation of these waits. A zero-return import stub is indistinguishable
from a pending child for WNOHANG; forwarding it would fabricate a successful
wait query. The native adapter therefore explicitly returns ENOSYS for valid
options, including blocking/nohang/null-status calls, without reading or writing
the destination. This is a port limitation, not a statement that physical PS4
kernels lack all child waiting. Native child ownership, BSD option/status encoding
and signal translation must be established before enabling a native backend.
No guessed ECHILD or successful reap is returned.

Native tests verify this honest unavailable boundary. A fake zero return fails
fixture line 86; the normal source is restored before final execution. Host and
native reports are separate under verification.json waitpid. Extracted SDK object
hashes record the wrapper audit; no SDK/emulator modification is involved.

The actual client now reaches execv during relocation. That says nothing about
whether its runtime uses child processes. Constructors/JNI_OnLoad and gameplay
have not run. MCP is unavailable before startup, so standalone probes cover this
boundary. Physical PS4 process waiting remains unverified.
