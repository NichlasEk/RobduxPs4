# Android formatted output

The stdio provider adds fprintf/vfprintf, printf/vprintf, snprintf/vsnprintf,
sprintf/vsprintf, asprintf/vasprintf and four fortified sprintf/snprintf variants.
All FILE handles pass through the existing API21 __sF/API26 pointer translation.
Modern printf/vprintf and puts honour the guest's mutable stdout slot.

The shared validator copies the complete format before consuming arguments or
writing formatted bytes. Native libc performs ordinary integer, double, string,
character and pointer formatting through a va_copy. SysV x86-64 GP/SSE register
and stack arguments are tested using actual NDK ELFs, including repeated use of
the caller's va_list. Legacy D/O/U and q spellings are normalised. Native pointer
text and locale behaviour remain implementation-defined; this is not complete
Bionic printf conformance or an Android locale implementation.

Android long double is binary128; Orbis uses extended80. Every L conversion is
therefore rejected with Android ENOTSUP before native argument decoding. Wide
characters/strings and %m are also rejected: blindly using native errno or a
native locale would be incorrect. Positional arguments above 9 are rejected to
respect the SDK's NL_ARGMAX. Invalid formats return EINVAL, oversized numeric
width/precision fields EOVERFLOW. The native errno cell is preserved and failures
populate the guest cell. Allocation failures return ENOMEM; OOM is not injected
by these tests. asprintf/vasprintf clear the output pointer before validation.

Bionic forbids %n: the adapter aborts rather than writing through the argument.
Known fortified capacities are checked; overflowing sprintf and an oversized
snprintf request abort. SIZE_MAX compiler bounds retain ordinary sprintf's
caller-owned capacity contract. Six isolated host subprocesses verify SIGABRT
for both NDK APIs; native fatal-signal behaviour is not established here.

Android logging now uses the same validator. Its previous blind native
vsnprintf forwarding could interpret binary128 incorrectly. Invalid formats
emit no log record; ordinary logging and fatal assertion tests still apply.

## Native SDK write correction

The pinned OpenOrbis __stdio_write callback has a separate fd 0..2 path. The
archive's disassembly shows it treating a NULL vector as an error even when its
length is zero, and ignoring _write return values. In the real native fixture,
stdout printed its line but vfprintf returned -1, ferror=1, guest errno=EIO.
Registering the missing emulator writev alias alone did not cure this failure.

A local --wrap=__stdio_write callback now sends only non-empty vectors to native
writev, advances on partial writes, retries EINTR and sets the SDK error state on
failure. Empty flushes perform no syscall. The prefix offsets are statically
asserted against the same hash-pinned SDK archive used for the existing lstat
and FILE error adaptations. The SDK installation is unchanged. The original
archive remains byte-identical, and only the pre-existing lstat member is
excluded from its build-only copy. The callback is native SDK adaptation, not
an Android FILE layout exposed to clients.

The separate emulator patch registers the actual POSIX writev import
Z2aKdxzS4KE with its existing implementation. The previous executable is retained
as build/emulator-fd-build/shadps4-before-writev-alias. This does not extend its
vector IO semantics for arbitrary devices, sockets or concurrent close/reuse.
Native empty-flush and closed-descriptor/error tests are independent of the
Android wrapper. Partial writes and EINTR in this callback are not fault-injected.

## Evidence and limits

format_probe loads API21 and API26 fixtures through the real Bionic linker.
They check mixed arguments spilling both register classes onto the stack,
positional widths/precisions, integer lengths, floats, UTF-8 bytes, embedded NUL,
zero capacity, truncation, canaries, allocated strings, fortified bounds,
unsupported-format rejection, errno isolation, read-only errors, standard-stream
identities and redirected stdout. Two Android threads write 64 records to one
FILE, and both guest and independent native readers require each record once.
Native stdout/stderr lines are additionally observable in the emulator logger;
this is not physical console IO or a byte-perfect terminal capture.

Disabling binary128 rejection fails the host fixture. The native pre-callback
run fails after printing stdout; the pre-alias emulator fails with the final
artifact. Current reports, repeats and hashes are in verification.json under
formatted_output. Cordial MCP cannot reach this ABI before client relocation,
so the standalone NDK fixture is necessary. The subsequent
[formatted-input adapter](SCANNING.md) adds the scanf family with explicit limits.
At this output milestone, the client refused the missing remove import before constructors;
JNI_OnLoad, login/gameplay and physical PS4 execution remain unverified.
