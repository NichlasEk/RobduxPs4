# Socket address, datagram and integer-option adapters

The provider exports socket, bind, connect, getsockname, getpeername, sendto,
recvfrom, getsockopt and setsockopt. Network module initialization is shared
with the resolver. Actual Orbis/POSIX descriptors are used and close/fcntl stay
on the existing descriptor path. No replies, addresses or successful operations
are fabricated.

## Address and descriptor boundary

Android AF_INET/AF_INET6 (2/10) map to native families (2/28 on Orbis). IPv4 and
IPv6 structures are 16/28 bytes on both sides, but Orbis has separate one-byte
length/family fields where Android has a two-byte family. Port/address/flow/
scope offsets are compile-time checked; conversions use local native storage.
The SDK sockaddr_storage family field is not used to interpret concrete addresses.
The socket() and input-address adapters support only IPv4/IPv6; other families,
including AF_UNIX and AF_UNSPEC UDP disconnection, return EAFNOSUPPORT.
[Socketpair](SOCKETPAIRS.md) separately supports unnamed local pairs and their
output-address queries. Short/oversized input addresses fail.

Output address buffers receive only their supplied capacity and report the full
address size, including capacity zero and a null pointer with zero capacity.
Native calls never receive the guest's address buffer. Empty datagrams still
return the sender address. Native errno is preserved and failures set Android
errno, including EADDRINUSE, ENOTCONN, EAGAIN and ECONNREFUSED.

SOCK_STREAM/SOCK_DGRAM creation is supported. Android SOCK_NONBLOCK/CLOEXEC are
removed from the type and applied through real fcntl operations, with close on
setup failure. Datagram send/receive sizes above INT_MAX explicitly fail with
EMSGSIZE, matching this backend's bounded transfer domain. PEEK, DONTWAIT,
WAITALL, NOSIGNAL and OOB are mapped; other flags return ENOTSUP.
OOB send/receive and exception readiness are exercised by the later [select](SELECT.md) fixture. The installed SDK's
MSG macros are Linux values despite the raw Orbis interface using BSD values.
DONTWAIT/PEEK are exercised on an otherwise blocking socket. WAITALL and SIGPIPE
suppression on TCP traffic are not claimed tested by this UDP increment.

## Options

The supported integer SOL_SOCKET options are REUSEADDR, TYPE (read only), ERROR
(read only), BROADCAST, SNDBUF, RCVBUF and KEEPALIVE. IPPROTO_TCP/TCP_NODELAY is
also supported. Unknown levels/options return ENOPROTOOPT. Reuse-port,
linger, timeouts, multicast and other option layouts are not exposed yet.

Android SOL_SOCKET and option numbers are translated. Gets use native local
four-byte storage, then copy at most the guest capacity and return the copied
length (unlike getsockname's full address length). SO_ERROR's *payload* is also
translated from native errno to Android errno. The real error is consumed by
reading it. Setters copy only a complete integer before making the native call.

## Verification and emulator corrections

The actual NDK ELF fixture exchanges binary datagrams on IPv4 and IPv6 loopback,
checks both native address readback and guest structure contents, every short
address length, unaligned guarded buffers, peer names, duplicate binds,
per-call nonblocking receive, peeking, zero datagrams, return width and errno.
It checks socket flags, integer option buffer truncation, REUSEADDR and real
TCP_NODELAY state on stream sockets. Sending to a freshly closed local UDP port
checks ICMP ECONNREFUSED through SO_ERROR on both families and that a second
read clears it. A host control deliberately copies a full address into a short
buffer; the canary check fails. No external network is needed for this fixture.

The independent emulator required:

- Existing getsockname/getpeername implementations registered under libkernel,
  matching SDK imports (they were only registered under libScePosix).
- IPv6 domain and bounded address conversion for bind/connect/sendto/recvfrom
  and local/peer names. Earlier helpers only allocated/copied IPv4 storage.
- Sender-address output on zero-length datagrams, with accurate output lengths.
- Signed 64-bit raw send/sendto returns. The former int return exposed an error
  as 4294967295 instead of -1 to an ssize_t caller.
- Host errno-to-Orbis translation inside SO_ERROR. Copying Linux's 111 directly
  made the Orbis-to-Android adapter report EIO instead of ECONNREFUSED.
- Native MSG_NOSIGNAL mapping to the real Linux flag.

The original emulator fails the signed-return check on the final probe. The
saved pre-SO_ERROR binary reaches real ICMP but fails with Android error 5;
the corrected one reports 111 for both families. Reports retain binary hashes.

The BSD flag contract is based on the [FreeBSD 9 socket definitions](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/sys/socket.h)
and local SDK headers/objects; physical Orbis semantics remain unmeasured.
The emulator's network initialization remains a dummy. The later
[ioctl fixture](IOCTL.md) additionally checks TCP data exchange over a native
listener/accepted pair. Subsequent increments added guest accept, socketpair,
message vectors and UDP FIONREAD; see their dedicated probes and current ledger.
Physical PS4 execution remains unverified. Successful
socket probes do not establish Roblox startup, login, gameplay or PSN behavior.

[Address-list resolution and name/service conversion](ADDRINFO.md) now use the
same bounded address conversion helpers as these socket adapters.

## Guest TCP accept, listen and shutdown

The guest now calls native listen, accept and shutdown. accept receives a full
native address in local storage and copies only the guest's declared capacity,
returning the full Android IPv4/IPv6 length. A null address ignores the length
pointer. Conversion or flag-setting failures close the newly accepted descriptor.
Accepted O_NONBLOCK and FD_CLOEXEC are cleared explicitly to match Linux accept,
including when the listening descriptor has both set. Native errno is preserved;
errors enter the Android errno cell. shutdown accepts only directions 0, 1 and 2.

The expanded NDK fixture establishes 50 loopback TCP connections per execution:
18 IPv4 and 30 IPv6 capacity cases, plus a null-address case for each family.
It checks address bytes and canaries for capacities 0..17 and 0..29, respectively,
nonblocking empty accept with unchanged output, cleared accepted descriptor flags,
and EBADF errors. Delayed-thread sends split a five-byte message into one plus
four bytes to exercise MSG_WAITALL on accepted sockets. Half-close produces EOF
at the peer while a reply in the reverse direction remains deliverable.

The independent emulator needed full sockaddr_storage and bounded IPv4/IPv6
conversion in accept, plus initialization of the accepted PosixSocket's type
from the listener. The previous emulator fails the final guest fixture; the
corrected emulator passes. [accept4](ACCEPT4.md) was added subsequently with
explicit requested flags and a documented non-atomic fallback. Raw BSD nonblocking inheritance, interrupted
accept and descriptor-exhaustion paths remain unverified. This adapter clears
accepted flags irrespective of the underlying inheritance policy.

Reports, exact artifact hashes, regression scope and controls are recorded under
stream_sockets in verification.json. These tests do not prove physical PS4 or
Roblox gameplay.

Final regression: 33 native probes and two socket/addrinfo repeats pass, with
nine byte-identical earlier reports retained. All 50 host tests, 20 socket
repetitions, Cargo release and 1885 Rust tests pass (38 ignored). The same final
socket binaries fail fragmented MSG_WAITALL on shadps4-before-accept. The real
client advances to missing isspace before constructors/JNI_OnLoad.

## Android ancillary header traversal

`__cmsg_nxthdr` now uses Android's 56-byte msghdr and 16-byte cmsghdr, with
8-byte alignment. It checks that the current header and the next header fit,
and rejects pointer/length arithmetic overflow without changing either errno.
The next header's own payload length is deliberately not interpreted: Bionic
examines it on the following call. A zero current length can return the current
header, matching Bionic; callers must use CMSG_OK when validating received data.

The NDK socket fixture covers alignment, offsets, exact/truncated tails, zero
lengths, overflowing lengths and unchanged buffers/errno. An always-null helper
fails at line 140. Message I/O was added in the subsequent
[message adapter](MESSAGES.md); its current scope and limitations are documented
separately. The earlier ancillary-only client diagnostic stopped at recvmmsg.
