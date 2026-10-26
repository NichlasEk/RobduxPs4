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
Only IPv4/IPv6 are supported; other families, including AF_UNIX and AF_UNSPEC
UDP disconnection, return EAFNOSUPPORT. Short/oversized input addresses fail.

Output address buffers receive only their supplied capacity and report the full
address size, including capacity zero and a null pointer with zero capacity.
Native calls never receive the guest's address buffer. Empty datagrams still
return the sender address. Native errno is preserved and failures set Android
errno, including EADDRINUSE, ENOTCONN, EAGAIN and ECONNREFUSED.

SOCK_STREAM/SOCK_DGRAM creation is supported. Android SOCK_NONBLOCK/CLOEXEC are
removed from the type and applied through real fcntl operations, with close on
setup failure. Datagram send/receive sizes above INT_MAX explicitly fail with
EMSGSIZE, matching this backend's bounded transfer domain. PEEK, DONTWAIT,
WAITALL and NOSIGNAL are mapped; other flags return ENOTSUP. The installed SDK's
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
The emulator's network initialization remains a dummy. Existing accept and
sendmsg/recvmsg paths are not certified by these changes. The later
[ioctl fixture](IOCTL.md) additionally checks TCP data exchange over a native
listener/accepted pair. Guest listen/accept/accept4, shutdown, message vectors,
UDP FIONREAD and physical PS4 execution
remain unfinished. Successful
socket probes do not establish Roblox startup, login, gameplay or PSN behavior.

[Address-list resolution and name/service conversion](ADDRINFO.md) now use the
same bounded address conversion helpers as these socket adapters.
