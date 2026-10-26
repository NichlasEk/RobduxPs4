# Address lists, names and services

The provider exports getaddrinfo, freeaddrinfo, gai_strerror and getnameinfo.
It calls the real native resolver and owns a separate Android list. Each
48-byte Android record has canonname at offset 24, address at 32 and next at 40;
the native SDK swaps the first two pointers. IPv4/IPv6 family/length conversion
is shared with the socket provider in socket_address.h. Addresses are stored
inside their own nodes; canonical names are copied. The native list is freed
before publishing the guest list. Partial allocation failures free every owned
node/name and return EAI_MEMORY with a null result. freeaddrinfo(NULL) is valid.

Hints default to zero flags, AF_UNSPEC and unspecified transport/protocol; the
native resolver always receives explicit hints, avoiding glibc's different
null-hints defaults. Android's AI_MASK accepts PASSIVE, CANONNAME, NUMERICHOST,
NUMERICSERV and ADDRCONFIG. Declared ALL/V4MAPPED/V4MAPPED_CFG bits are rejected,
as in the examined bionic implementation. Families are UNSPEC/INET/INET6;
transport validation and malformed hints use Android error numbers. Numeric
ports above 65535 are rejected instead of silently wrapping. Unspecified
transport produces stream/datagram results, not an unsolicited raw socket.

Numeric/null nodes are resolved before applying ADDRCONFIG. For names with
AF_UNSPEC, ADDRCONFIG uses the native resolver's configured-family policy.
**Remaining difference:** Android's per-network route/connectivity checks and
netd policies are not reproduced. The fixture records which families the real
backend returned; that is not proof of global IPv6 reachability. Address ordering,
local hosts policy, DNS caching and resolver retries also belong to the native
backend. There is no synthetic DNS answer or emulated netd success.

## Service database and name conversion

The unchanged Android 15 built-in services.h supplies 545 service/protocol/alias
entries. A bounded, allocation-free decoder handles names, aliases and reverse
port lookup. Named services are converted to numeric ports for native resolution,
then applied per transport to the returned addresses. This fixes the observed
native failure opening /etc/services without creating a host-file dependency.
Unknown service/protocol combinations return EAI_SERVICE. The raw generated
data and provenance are in third_party/bionic; the decoder is local code.

getnameinfo accepts the Android ABI's size_t buffer capacities, uses bounded
local native buffers and copies only the required output bytes. Its address
length remains 32-bit. Null/zero-length output buffers are ignored. Service is
written before hostname processing, including when hostname conversion fails.
Too-small service/IPv4 buffers return EAI_MEMORY; too-small numeric IPv6 host
buffers return EAI_OVERFLOW, matching the examined bionic distinction. Numeric
host plus NAMEREQD fails with EAI_NONAME. NOFQDN is accepted and ignored as in
that bionic version; other unknown bits fail with EAI_BADFLAGS. IPv4 multicast/
experimental/zero-prefix and relevant IPv6 special addresses force numeric
formatting. Reverse DNS is delegated to the real native resolver.

Native negative EAI values become Android positive codes. EAI_SYSTEM translates
native errno into the separate Android errno cell; other results leave it alone.
Native errno is restored on every path, including list destruction. The 16
English gai_strerror descriptions retain their upstream BSD notice. Bounds are
1024 native list entries, 1024 canonical-name bytes, 1025 reverse-host buffer
bytes and 256 service-name buffer bytes. Non-IP families and per-network Android
resolver APIs remain unsupported. Concurrent mutation of a returned list is not
certified.

## Verification and the SDK socket fallback

The NDK fixture checks actual Android offsets, independent list lifetime,
canonical-name copies, default stream/datagram results, wildcard addresses,
IPv4/IPv6 bytes, numeric/service flags, errors, canaries, partial output ordering,
zero and 2^32 output capacities, and 128 numeric lookups across four worker
threads. It performs
real example.com DNS, an .invalid negative query, ADDRCONFIG, and a required PTR
lookup for 1.1.1.1. Service tests cover http/https/domain/ntp/tftp, www alias,
transport mismatch, unknown service and both transports. Host controls inject
three allocation failures, track complete guest cleanup/native-list release,
force EAI_SYSTEM, and reject a fabricated constant address.

The native SDK socket wrapper already retries creation flags with a plain
socket followed by fcntl on EPROTONOSUPPORT/EINVAL. Its resolver exercised this
path, but the emulator aborted on the initial unknown type. The separate patch
now returns EPROTONOSUPPORT, consistent with FreeBSD socreate, so the existing
SDK fallback runs. Raw native checks verify CLOEXEC/NONBLOCK readback, actual
EAGAIN and invalid-type failure. The SDK archive is unchanged; the emulator
does not pretend to implement the Linux creation bits directly. The existing
SDK fallback does not propagate a failed fcntl; that error case is not fixed or
certified here. Physical Orbis behaviour remains unmeasured.

Controls retain the pre-fix emulator and pre-service-database provider binary.
The latter uses the same final NDK fixture but a different, explicitly recorded
eboot hash. Reports/hashes and regression/repeat scope are in verification.json.
No client constructors, JNI_OnLoad, login, gameplay or physical PS4 success is
established by these fixtures.

Final regression: 33 native probes plus two repeats pass; nine earlier reports
are retained only for identical binaries. All 50 host tests, 20 addrinfo repeats,
Cargo release and 1885 Rust tests pass (38 ignored). The real client now stops
at missing accept, before constructors/JNI_OnLoad.

Behaviour references:

- https://android.googlesource.com/platform/bionic/+/refs/tags/android-15.0.0_r1/libc/dns/net/getaddrinfo.c
- https://android.googlesource.com/platform/bionic/+/refs/tags/android-15.0.0_r1/libc/dns/net/getnameinfo.c
- https://android.googlesource.com/platform/packages/modules/DnsResolver/+/refs/tags/android-security-15.0.0_r16/getaddrinfo.cpp
- https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/uipc_socket.c
