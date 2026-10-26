# IPv4 host-name resolution

`gethostbyname` now calls the real native `gethostbyname_r`, with an independent
result structure and growing result buffer per guest thread. The NDK's 32-byte
`hostent` layout is constructed explicitly, including terminated alias/address
arrays supplied by the native resolver. Addresses are four network-order bytes.
Storage remains valid until the next lookup on that thread and is freed by its
TLS destructor. The native SDK's global non-reentrant hostent/h_errno storage is
not used. Android `__get_h_errno` has a separate per-thread cell alongside guest
errno. Native errno is restored after each call; NETDB_INTERNAL errors translate
the native errno domain. Allocation failures report ENOMEM, and ERANGE retries
grow the buffer up to 1 MiB, after which ERANGE is explicit.

On Orbis, the provider loads the network module and initializes networking once,
checking both return values. A startup failure is retained and reported as
TRY_AGAIN/EIO; automatic network-module initialization retries are not implemented.
No PSN APIs are called. This increment does not implement getaddrinfo, IPv6,
reverse lookup, IDN conversion, guest sockets, cancellation or signal safety.
Normal connection/offline DNS behavior is still supplied by the platform resolver.

## Evidence and SDK/emulator limitations

The NDK fixture checks exact numeric IPv4 bytes, names, result layout/list bounds,
four distinct live result/h_errno cells, preservation while peers resolve, 128
repeated numeric lookups, four concurrent real DNS lookups, main-thread DNS,
NXDOMAIN for a reserved `.invalid` name, and recovery after failure. Host-only
backend injection checks three ERANGE retries and NETDB_INTERNAL/EIO translation.
A constant fabricated answer fails the fixture. The live DNS tests require a
working network; they do not hardcode the changing addresses of example.com.

The independent native backend probe checks numeric results, DNS configuration
canaries and invalid arguments, UDP descriptor nonblocking/close-on-exec readback,
and real DNS. The pinned SDK's `resolvconf.lo` interprets sceNetGetDnsInfo's return
value as a count of 0..2 servers. The original emulator returned zero and wrote
nothing. Its Linux implementation now reads up to two distinct configured IPv4
nameservers from /etc/resolv.conf, returns their count, rejects invalid arguments,
and reports an error if no IPv4 server is available. It does not substitute a
public resolver or implement IPv6-only host DNS configuration.

The emulator's fcntl now operates on actual socket descriptors. SDK res_msend.lo
calls F_SETFL with 0x100004: O_CLOEXEC plus O_NONBLOCK. The installed headers
define O_CLOEXEC as octal 04000000, exactly 0x100000. That creation-only bit is
ignored by F_SETFL; FD_CLOEXEC is changed only by F_SETFD. This follows the BSD masking
contract, inferred for physical Orbis and not yet measured there. Unsupported
mutable bits still fail. Evidence includes SDK object disassembly and the source:

- [OpenOrbis res_msend.c](https://github.com/OpenOrbis/musl/blob/master/src/network/res_msend.c)
- [FreeBSD 9 kern_fcntl](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/kern_descrip.c)

The SDK's erroneous F_SETFL close-on-exec request is not promoted to a real
FD_CLOEXEC change. Its early F_SETFL-error path also lacks socket cleanup; that
inherited SDK limitation is not claimed fixed by the adapter. The SDK archive
is unchanged. The emulator's sceNetInit remains a dummy and does not prove real
console network startup. Resolver-create/pool APIs are not used by this path.
The SDK can import getsockname under libkernel, which the emulator currently
only registers under libScePosix; the exercised IPv4 DNS path did not execute
that unresolved import. Guest socket support is the next separate ABI task.

See verification.json and HANDOFF.md for artifact-matched results. No login,
Roblox startup or physical PS4 networking is established by these tests.

The later [addrinfo adapters](ADDRINFO.md) add owned IPv4/IPv6 address lists,
name conversion and the bundled Android service database.
