# Current CPU query

sched_getcpu forwards to sceKernelGetCurrentCpu on Orbis, preserving native
errno and translating negative kernel errors into Android errno/-1. Linux hosts
use native sched_getcpu. Successful CPU numbers are returned unchanged without
changing guest errno. No host CPU number is substituted into the native port.

The NDK fixture calls the actual import. Probe-only link wrappers return 7, 0
and ENOMEM, while counting exactly one backend call per query. The host also
pins only the probe's own thread to two CPUs from its original allowed set,
checks the real current CPU through the Android call, and restores/verifies the
original affinity mask. Production code has no affinity changes or injections.

The pinned emulator sceKernelGetCurrentCpu returns constant zero. A real import
call is verified, but that does not prove scheduling placement, migration or
physical console CPU numbering. Controlled nonzero/error values verify the
adapter independently. A negative control replacing the native call with zero
is rejected in mode 1 at fixture 70; the production path is restored for final verification.

The initial build lacked _GNU_SOURCE in the NDK fixture. Tests accidentally
launched against older artifacts are excluded from this increment's evidence.
Only the successful fixed builds, updated host report and final emulator
reports in verification.json substantiate the change. MCP cannot attach before
client relocation; the independent NDK fixture exercises this ABI instead.
The actual client next stops at statvfs, before constructors/JNI_OnLoad.
Physical PS4 and gameplay remain unverified.
