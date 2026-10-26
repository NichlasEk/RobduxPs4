# Android uname layout and native identity queries

The NDK utsname ABI contains six 65-byte arrays, alignment one, total 390 bytes.
The provider uses its own Android layout and a private source record, never a
native struct cast. Host builds call uname once and copy each actual field.
Orbis builds query kern.ostype, kern.hostname, kern.osrelease, kern.version,
hw.machine and kern.domainname via read-only sysctlbyname. FreeBSD __xuname.c
and kern_mib.c establish the source fields; physical PS4 availability is INFERRED.
The SDK uname itself is an ENOSYS stub, as audited during hostname work.

Every source field is initially sentinel-filled, with capacity 1024. Success
requires a bounded NUL-inclusive returned length with its first NUL at the end.
Only after all fields pass is a zero-initialised Android structure copied to the
guest. Each native string is limited to 64 bytes plus NUL, with zero-filled tail.
A longer valid source is truncated to the Android field width; no unsupported
kernel name, version or architecture is fabricated. Native sysctl lengths above
the private 1024-byte limit fail rather than expose incomplete information.
SDK errno and the separate kernel __error cell are preserved independently;
only Android errno changes on failure. Null output returns EFAULT.

The actual host result matches native uname field-by-field, without printing
machine identity. In the pinned emulator sysctlbyname is an unavailable stub;
it returns no output, so the adapter detects that and returns EIO with the entire
guest buffer untouched. This is not successful native system identification.

The NDK fixture asserts size/alignment/all field offsets. Seven controlled reader
modes cover ordinary values, partial permission failure, success-without-output,
a malformed final field, 127-byte values truncated to 64, empty values and an
oversized returned length. It verifies zero tails, canaries, guest/native errno
and atomic output failure. Controlled reader substitution exists only in the
standalone synthetic probe; actual client resolution uses the production reader.

Removing returned-NUL validation fails mode 2 at fixture line 15; the normal validation is restored. Reports, control
result, artifact hashes and source provenance are in verification.json uname.
Native sysctl support, real-console output and physical ABI remain unverified.
SDK/emulator sources were not modified. Hostnames and other identity strings
remain absent from logs and documentation.

Actual client relocation reaches writev before constructors/JNI_OnLoad. MCP
cannot attach before startup, so standalone NDK/native probes cover this ABI.
No client frame or gameplay is claimed.
