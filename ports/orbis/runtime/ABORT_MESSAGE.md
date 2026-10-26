# Android abort-message diagnostics

android_set_abort_message copies its input into native-owned process-lifetime
storage. The first successfully published message wins; subsequent calls do
not replace it. A null input becomes "(null)" and an empty string remains empty.
Native and guest errno are preserved. Allocation failure leaves the slot empty,
allowing a later retry. A lock-free atomic pointer publishes a fully copied,
immutable string; losing concurrent candidates are freed. There is no runtime
reset or guest-accessible readback API.

These copy/first-message/null semantics follow the primary Bionic implementation:
https://android.googlesource.com/platform/bionic/+/8880cab65/libc/bionic/android_set_abort_message.cpp
The port uses its own diagnostic storage, not Bionic's magic record, VMA name or
debuggerd/tombstone ABI. The retained native allocation is deliberately excluded
from guest mallinfo and is reclaimed by the OS at process exit.

The guest abort, __assert and __assert2 providers write the retained explanation
to stderr before native abort. Literal percent signs remain text. Setting the
message itself does not print or terminate. Output is best-effort stdio and is
not async-signal-safe; arbitrary native crashes, signal handlers, stack/fortify
failures and Android tombstone integration are outside this increment.

The NDK fixture races four workers with 8192-byte stack messages, overwrites the
source buffers, then verifies the complete retained copy and first-writer rule.
The native probe injects allocation failure before a successful retry and reads
back the complete diagnostic file. A no-op setter control is rejected. Two
successful shadPS4 runs exercise this path; this is not a long-run stress test.
Five host subprocesses verify actual SIGABRT plus copied/NULL/empty diagnostics
for abort and assertions. Fatal termination itself has not been re-tested in
shadPS4 or on physical PS4 in this increment.

MCP cannot attach before relocation, so these tests use the real Bionic loader.
See verification.json for artifacts and reports. The actual client next stops
at openlog before constructors/JNI_OnLoad; Roblox startup remains unverified.
