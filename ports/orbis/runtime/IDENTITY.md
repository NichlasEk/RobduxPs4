# Identity getters and ownership failure boundary

getuid, geteuid, getpid and getppid forward through typed native functions with
32-bit UID/PID ABI checks and preserved native errno. NDK calls verify matching
values, repeatability and guest errno preservation. These functions exist in the
installed libkernel export library; they do not use invented user/process IDs.

fchown is different. The installed SDK object and its generic syscall function
both return -1 with native ENOSYS (78); the installed libkernel export library
has no chown/fchown entry. The adapter preserves this real failure and maps it to
Android ENOSYS (38), including the unsigned -1 UID/GID sentinels. It does not
claim successful ownership changes or maintain a separate ownership registry.
Whether Roblox tolerates this error is unknown until its constructors/runtime
can execute. This is an explicit remaining native capability gap, not proof that
the PS4 kernel itself has no ownership syscall.

The NDK fixture expects EBADF for host fchown on an invalid descriptor and tests
no-change/current-owner requests on its own file. On Orbis it requires ENOSYS
for both valid and invalid descriptors and checks unchanged metadata. Replacing
the implementation with unconditional success fails the control. Files created
by the fixture must report the current effective UID. Arbitrary ownership
transfer, credential changes, multiple users and physical PS4 remain unverified.

The original emulator returned virtual UID 1 and PID 0xBAD1, while missing geteuid
and getppid imports were resolved to zero-return stubs. The test-tool patch now
uses host-backed real/effective UIDs and parent PID. Its existing shared GLOBAL_PID
source uses host getpid on POSIX so existing kernel PID validation stays consistent;
the existing getpid registration remains in pthread.cpp. Host-backed stat/fstat
also copy actual UID/GID. This is the Linux verification model, not a claim about
PS4 hardware IDs. Windows identity behavior is not validated by this patch.

The Linux runner walks only descendants of its own xvfb-run process, identifies
the exact emulator executable and captures UID/eUID/PID/PPID from /proc. The
fixture's printed values must independently match that snapshot. Missing,
duplicate or mismatched identity data rejects the result even when the guest
prints PASS and exits zero. Repeated runs must demonstrate distinct actual PIDs.
The retained prepatch binary is build/emulator-fd-build/shadps4-before-identity;
its same-artifact run is rejected by this external check.

Reports, hashes and remaining ownership limitations are in verification.json.
Cordial MCP cannot execute this pre-client Orbis ABI. Client relocation now
stops at mmap; constructors, JNI_OnLoad and gameplay have not run. The loader's
existing private snapshot mapper is not a general-purpose mmap implementation.
