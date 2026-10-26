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


## prctl task names

The prctl provider implements PR_SET_NAME (15) and PR_GET_NAME (16) for the
calling thread. Orbis uses scePthreadRename/scePthreadGetname; host builds use
pthread_setname_np/pthread_getname_np. SET_NAME truncates to 15 bytes and adds a
terminator, unlike the pthread naming API's overlength rejection. GET_NAME copies
exactly 16 bytes with zero padding. Native names are read into a private 33-byte
buffer before exposing the Android-sized record. Null pointers return EFAULT;
non-null inaccessible pointers remain outside the fault-safe contract.

Other options return EINVAL without fetching variadic arguments or changing
process state. This includes dumpability/security/process-control options; those
are not implemented or reported successful. syscall(SYS_prctl, ...) is still
unsupported by the separate bounded syscall dispatcher. Only the named libc
entry point is newly supported. Native errno is preserved.

The NDK fixture checks short, long and empty names, 16-byte padding/canaries,
pthread_getname_np readback, errors, and four concurrent worker names without
changing the parent's name. The parent name is restored. A separate Linux prctl
reference confirms truncation/padding; a no-op provider fails guest line 24.
All 64 host tests and 20 process-control repetitions pass. Native Orbis probes
run in the isolated emulator; physical-console naming behavior remains untested.
The actual client now stops at pthread_getschedparam before constructors and
JNI_OnLoad. No Roblox call into prctl has been observed yet.
