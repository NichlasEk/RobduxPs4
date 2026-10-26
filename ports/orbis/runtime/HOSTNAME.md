# Android hostname boundary

The official client needs gethostname during relocation. The NDK signature uses
char* and size_t. Bionic copies the name including NUL only if the destination is
large enough; it reports ENAMETOOLONG without copying otherwise. Source audit:
https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/gethostname.cpp
The fetched source hash is recorded in verification.json.

The SDK's libc gethostname calls uname, whose SDK implementation is an ENOSYS
stub. The Orbis adapter instead calls libkernel sysctlbyname for kern.hostname,
with null newp and zero newlen. The FreeBSD interface contract is documented at
https://man.freebsd.org/cgi/man.cgi?format=html&query=sysctlbyname&sektion=3
Successful physical PS4 support is INFERRED, not measured. The temporary buffer
supports at most 255 bytes plus NUL. Failed queries never copy private output.
Kernel __error storage and SDK errno are saved independently; Android errno is
translated only on failure. No hostname is fabricated or printed in test logs.

The host backend uses uname and is checked against host gethostname. The native
emulator's sysctlbyname is an unresolved stub returning zero without output. A
sentinel buffer and strict returned-length/NUL validation turn this into EIO.
This is measured failure handling, not successful native hostname retrieval.

The NDK fixture checks every undersized capacity, exact fit, canaries, unchanged
output on failure and preserved guest errno on success. Seven controlled reader
modes exercise ordinary/empty/255-byte names, permission failure, absent output,
zero length and oversized length. Only the synthetic probe replaces its reader;
the actual client uses the production backend. Removing capacity validation fails
mode 0 at fixture line 17; the normal implementation is restored. Final reports,
artifact hashes and host results are under verification.json hostname.

The client diagnostic now reaches pthread_attr_setschedparam. Diagnostic PASS
means the expected missing prerequisite was observed; Roblox did not start.
The MCP cannot inspect these calls because relocation fails before client startup,
so standalone native and NDK probes cover this boundary. Physical PS4 behaviour,
constructor execution, JNI startup and gameplay remain unverified.
