# Native thread identity and bounded syscall dispatch

gettid uses scePthreadGetthreadid on Orbis and Linux gettid on the host. Android
syscall currently routes only x86-64 getpid (39), getuid (102), geteuid (107),
getppid (110) and gettid (186). These call the existing native identity APIs.
Other numbers return -1/Android ENOSYS without reading their variadic arguments
or touching pointed-to memory. Linux syscall numbers are never passed through
to Orbis. In particular, this is not a futex implementation.

The NDK fixture keeps four workers alive together, compares each guest ID with
an independent native callback, checks uniqueness and stable gettid/syscall
results, verifies process/user identities and untouched unknown/futex-call
arguments. A PID-substitution control fails. The emulator supplies its own
native guest-thread IDs; this is not proof that those IDs equal Linux host TIDs.
Physical PS4 remains untested.

## Priority boundary: Orbis nice changes are not implemented

Android/Linux PRIO_PROCESS operates on a task/TID, whereas the BSD setpriority
contract is process-based. The SDK's libkernel import library does export
setpriority/getpriority, but their physical Orbis scope remains INFERRED from
the BSD contract, not measured. Direct forwarding is not established as a
correct Android task operation.
Orbis FIFO priorities also are not Linux nice values. Worse, the pinned emulator
pthread_setprio/setschedparam implementations update stored metadata without
implementing _thr_setscheduler. A successful stored-value readback there would
not prove scheduling changed. Those paths are not used to claim priority support.

The Orbis setpriority/getpriority adapters therefore return -1/Android ENOTSUP
for valid selectors; invalid selectors return EINVAL. They do not mutate native
priorities. Supporting Linux-task nice semantics requires a real per-thread
backend, a justified policy mapping and independent scheduling verification.
No virtual nice value or success stub is stored. This boundary permits callers
to handle the failure, but does not establish that Roblox accepts it.

The Linux host uses real setpriority/getpriority. The fixture lowers each worker's
nice value, verifies it through a separate native read, and checks that the main
thread's value is unchanged. Workers then exit, so no privileged restoration is
needed. Host test precondition: inherited nice must be below 19. A no-op setter
fails the control. Probe-only injections separately verify that getpriority's
legitimate -1 result (errno zero) is distinguished from a real ESRCH error.
Guest and native errno remain isolated.

Standalone NDK ELF probes are required because client relocation fails before
Cordial MCP can start. See verification.json for exact scope and execution
reports. Scheduling/futex support and client startup remain unfinished.

Reference contracts: [FreeBSD setpriority](https://man.freebsd.org/cgi/man.cgi?query=setpriority&sektion=2&format=html)
and [Linux getpriority/setpriority](https://man7.org/linux/man-pages/man2/setpriority.2.html)
(the Linux per-thread difference is documented under BUGS). These sources do
not prove physical Orbis kernel behavior.
