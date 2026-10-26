# Android tracing ABI and native unavailable boundary

The provider resolves Android ptrace. On Linux hosts it forwards to the native
Linux tracing API, consumes no fourth argument for peek requests and preserves
successful guest errno. A peek returning -1 is a valid machine word unless the
native errno cell reports failure. Native errno is restored after each call.

The argument convention is checked against the NDK header and AOSP source:
https://android.googlesource.com/platform/bionic/+/1d7077a1ce999ed97e7ed97f826ed6218a11fa09/libc/bionic/ptrace.cpp
The local audit copy is build/android-ptrace.cpp, hashed in verification.json.

The PS4 provider returns Android ENOSYS without consuming arguments or modifying
output. This is an explicit missing backend, not successful tracing. The pinned
emulator has only a ptrace name in its import catalogue and no registered kernel
implementation. SDK BSD requests, register layouts and signal conventions must
not be treated as Linux-compatible. Physical tracing remains unimplemented and
unverified; whether Roblox tolerates this failure is unknown until it runs.

The NDK fixture traces only a child created by the host probe. The child requests
tracing, stops itself, and the parent reads a known 64-bit value plus all bits
set, writes a replacement, reads it back and continues execution. The child
independently checks the modified memory and exits 42. After reaping, a peek
must fail with ESRCH. Guest/native errno is checked throughout. No other process
is attached to or inspected. Emulator tests verify ENOSYS for trace, peek, poke,
register-output and unknown requests, including untouched output buffers.

A native negative control returns false success instead of ENOSYS and fails at
fixture 115. The normal implementation is restored for final tests. MCP cannot
attach before relocation, so the independent NDK fixture runs through the real
Bionic linker. Reports and artifact hashes are in verification.json.

The actual client advances to a missing pipe import, still before constructors
and JNI_OnLoad. No client startup, frame, gameplay or physical PS4 result follows
from the passing diagnostic.
