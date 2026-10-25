# Android descriptor control

The typed fcntl adapter supports F_GETFD, F_SETFD, F_GETFL and F_SETFL. It reads a
variadic integer only for setter commands, preserving no-argument getter calls.
FD_CLOEXEC is passed through its verified bit value. Status flags are translated
between Android and native constants; changing APPEND/NONBLOCK preserves native
flags that Linux F_SETFL ignores. Other mutable requests and unsupported commands
return ENOTSUP rather than a fabricated successful result. Invalid descriptor
flags return EINVAL. Native errno is preserved, native errors become Android
errno, and successful calls preserve guest errno.

Linux x86-64 F_GETFL reports the kernel O_LARGEFILE bit even though glibc defines
O_LARGEFILE as zero. A captured host syscall trace exposed this difference; the
host adapter recognises the actual status bit. The Orbis path uses its own
constants. This host detail is not applied to PS4.

The NDK fixture verifies EBADF for invalid/closed descriptors, access mode,
initial CLOEXEC and NONBLOCK, CLOEXEC set/clear/readback, status round trips, and
actual bytes when APPEND is enabled and disabled. It also disables APPEND on a
file originally opened with it. Unsupported requests fail explicitly. Omitting
APPEND translation causes the fixture to fail; restored code passes.

The previous test emulator returned zero from unresolved fcntl/_fcntl/
sceKernelFcntl stubs, including F_GETFL on fd -1. The retained pre-fcntl binary
fails the exact final probe artifacts. The separate GPL emulator patch now uses
host fcntl on regular host-backed files, applies open-time CLOEXEC/NONBLOCK, and
controls append via the host descriptor instead of immutable fopen(a) mode.
Guest access mode is retained because the host stdio backend may use r+b for a
write-only guest descriptor. Unsupported emulator descriptor kinds fail with
ENOTSUP; Windows descriptor control is unsupported.

Limitations: duplication, locking/struct flock, ownership/signals, asynchronous
and direct-I/O setters, pipes/sockets/devices, competing control calls, actual
nonblocking waits and exec-inheritance effects remain unverified or unavailable.
CLOEXEC readback is not an exec test. No physical PS4 validation is claimed.
The existing emulator's O_SYNC/open permission handling is not repaired here.

Reports, binary/patch hashes and controls are in verification.json:descriptor_control.
Cordial MCP cannot execute this pre-client Orbis ABI. At that milestone client relocation reached
fchmod; constructors and gameplay have not run.
