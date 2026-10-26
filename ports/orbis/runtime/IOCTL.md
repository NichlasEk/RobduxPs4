# Descriptor ioctl boundary

The provider accepts Android's 32-bit request word. Its descriptor portion translates four requests
into actual native ioctl calls. FIONBIO changes nonblocking mode, FIOCLEX and
FIONCLEX set/clear close-on-exec, and FIONREAD queries available bytes. The latter
is currently supported for streams and native non-socket descriptors only.
UDP/other non-stream socket queries fail with Android ENOTSUP and leave output
untouched on both host and Orbis, even though Linux could answer them directly.
Unknown requests return ENOTTY without fetching a variadic argument. Known
no-argument requests also avoid reading a guest vararg; the SDK receives an
explicit null third argument because its wrapper unconditionally fetches one.

Pointed integers are copied through aligned four-byte native storage. Null
pointers fail with EFAULT. Successful FIONBIO does not rewrite the input;
FIONREAD writes only after native success. Guest errno is set on failure and
native errno is preserved on every path. Invalid non-null pointers retain the
same in-process memory-safety boundary as the other adapters.

The subsequent [terminal adapter](TERMINALS.md) additionally routes Android
TCGETS/TCSETS/TCSETSW/TCSETSF (0x5401..0x5404) through explicit termios conversion.
Its real PTY fixture covers both function and direct-ioctl calls. Other terminal
commands remain unavailable. The current client refusal is socketpair, before
constructors/JNI_OnLoad.

## Native contract and remaining UDP gap

Android numbers come from the pinned NDK asm-generic/ioctls.h: FIONREAD 0x541b,
FIONBIO 0x5421, FIOCLEX 0x5451, FIONCLEX 0x5450. Native BSD numbers are
0x4004667f, 0x8004667e, 0x20006601, 0x20006602 respectively, derived from
[FreeBSD 9 filio.h](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/sys/filio.h)
and the installed SDK's _IOC encoding. The SDK's ioctl.lo forwards the native
request unchanged. **INFERRED:** these BSD requests match physical Orbis;
this has not yet been measured on a console.

[FreeBSD 9 soo_ioctl](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/sys_socket.c)
reports the socket receive-buffer byte count for FIONREAD. Linux UDP instead
reports the next datagram's length. Do not silently forward the aggregate count.
A receive with MSG_PEEK is not a safe emulation: a local Linux experiment with
queued data and an ICMP error showed that peek returned ECONNREFUSED and consumed
SO_ERROR, while ioctl itself returned the queued length without consuming it.
The PS4 PEEKLEN flag is a research lead, not an established replacement contract.
No product socket-error shadow state or fabricated reply is introduced here.

## Validation boundary

The NDK ELF fixture receives real native pipe and IPv4 TCP endpoints from the
probe. It checks binary flags through guest fcntl, EAGAIN on an empty nonblocking
pipe, 5/3/0 unread pipe bytes, 12/9/0 unread TCP bytes with content checks,
unaligned pointed integers with adjacent canaries, no-argument requests,
invalid descriptors, null pointers, unknown requests and explicit unsupported
IPv4/IPv6 UDP queries. This proves TCP data transfer through the existing guest
sendto/recvfrom adapters, not guest listen/accept availability. The probe uses
native listen/accept only to prepare the TCP pair.

Host controls deliberately omit FIONBIO or replace FIONREAD with a constant
zero. Both must fail. The pre-ioctl emulator must fail the same native artifact's
initial pipe query. See verification.json for measured runs and exact hashes.
Initial descriptor-increment validation: 48 host tests, 20 host ioctl repetitions, 33 affected/new
native probes plus identical-artifact ioctl/socket repeats pass. Seven earlier
reports are retained for byte-identical guests. Cargo release and 1885 active
Rust tests pass (38 ignored). At that increment the client refused poll before constructors.

Regular-file counts, concurrent close/reuse, other terminal/device-specific ioctls,
UDP FIONREAD, physical PS4 execution and client startup remain unverified.

The separate emulator patch routes these four native requests to real Linux
ioctl for host-backed descriptors. Raw UDP byte queries explicitly remain
unsupported there too. Its getsockopt distinguishes an existing non-socket
(ENOTSOCK) from a missing descriptor (EBADF), so pipe queries can proceed.
The existing unrelated device ioctl dispatch remains available for other words.
