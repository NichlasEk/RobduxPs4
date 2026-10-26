# arc4random_buf via system entropy

arc4random_buf requests fresh bytes from sceRandomGetRandomNumber on Orbis and
getentropy on the host, in chunks no larger than 64 bytes. This honours the
pinned native API limit. No deterministic rand/random state or cached seed is
used. Success preserves native and Android errno. Zero length invokes no backend.
Backend failure aborts because the void API cannot report a partial buffer.
Android's fatal entropy-failure contract is also documented by its libc helper:
https://android.googlesource.com/platform/bionic/+/master/libc/bionic/bionic_arc4random.cpp

The pinned emulator patch already obtains native random bytes using host Linux
getrandom, retries EINTR, and fails if it cannot fill the request. No emulator
change is needed here. This verifies the Linux emulator backend; the physical
PS4 API's entropy quality has not been measured. No performance claim is made
for large requests; they currently require one backend call per 64 bytes.

An independent NDK fixture checks lengths 0, 1, 63, 64, 65, 257 and 4097. A link
wrapper supplies a known byte stream, rejects oversized calls and counts calls;
the fixture verifies every byte, surrounding canaries, zero-length NULL and
errno isolation. With the wrapper disabled, two real 257-byte samples differ.
That sample comparison detects constant output, not cryptographic quality.
The host additionally injects backend failure in a child and verifies SIGABRT.
The native failure/abort path has not been independently exercised.
A temporary zero-output replacement fails fixture 25 and was removed.

MCP cannot attach while relocation is incomplete, so fixtures use the real
Bionic loader. Final reports and artifact hashes are in verification.json.
Client loading next stops at sysinfo, before constructors/JNI_OnLoad; no actual
Roblox frame, gameplay or physical-console result is established.
