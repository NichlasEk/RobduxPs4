# IP address text conversion

The inet_pton/inet_ntop provider maps Android families 2/10 to native
AF_INET/AF_INET6 (2/28 on Orbis). Packed network-order address bytes need no
record translation. The SDK implements both conversions; the adapter uses
local buffers so invalid input and insufficient output capacity do not modify
the caller's destination. Unsupported families set Android EAFNOSUPPORT;
invalid text returns zero without changing guest errno. Short format buffers
set ENOSPC, and all paths preserve native errno independently.

The real API26 NDK fixture checks eight canonical IPv4/IPv6 addresses against
explicit byte arrays, including compressed and IPv4-mapped IPv6. It checks each
format capacity from zero through one byte beyond the required size, pointer
identity, surrounding canaries and errno. Ten malformed strings cover IPv4
shorthand, leading zeroes, range/trailing-space errors, duplicate IPv6
compression, excessive groups and zone identifiers. Unsupported families also
preserve destination bytes. Null or inaccessible pointers are not supported
extensions to the libc contract.

All 61 host tests and 20 inet repetitions pass. A host-only probe control maps
IPv6 requests to IPv4: the same guest fails line 12 after three IPv4 cases,
with native errno preserved. This control is not part of the runtime provider.
Native execution in shadPS4 passes; reports and exact artifacts are recorded
under native_inet in verification.json. The final inet repeat and real-client
diagnostic also pass, with matching executed artifact hashes. The SDK and
emulator are unchanged. This is not physical PS4 evidence.

At this milestone the client resolved these symbols and next refused utime before
constructors/JNI_OnLoad. MCP cannot inspect this pre-startup boundary, so the
standalone loader fixture and client diagnostic provide execution evidence.


## Interface name lookup

Production libc now exports if_nametoindex. Host builds use the native lookup;
Orbis opens a temporary IPv4 datagram socket and queries BSD SIOCGIFINDEX
(0xc0206920, 32-byte ifreq, 16-byte name and 16-bit index at offset 16).
The Linux ioctl constant/ifreq from the SDK's musl implementation is not used.
The socket is marked CLOEXEC and closed on both success and failure. Native errno
is restored. Zero/nonexistent/overlong names return zero with Android ENODEV;
null returns EFAULT. Other real backend failures propagate; a success with zero
index becomes EIO. There are no name aliases or invented interface numbers.

ABI references: the local PS4 payload SDK target/include/net/if.h and
sys/sockio.h agree with [FreeBSD 9 sockio.h](https://raw.githubusercontent.com/freebsd/freebsd-src/releng/9.0/sys/sys/sockio.h)
and [if.h](https://raw.githubusercontent.com/freebsd/freebsd-src/releng/9.0/sys/net/if.h).
Physical Orbis support for this ioctl remains INFERRED from those declarations,
not proved on a console. A physical kernel refusal remains a real failure.

The isolated emulator translates that BSD query to the host's if_nametoindex,
checks index width and writes only the two-byte output. The runner stages an
independently enumerated host interface list for the native NDK probe. Every
name/index is compared; nonexistent/empty/overlong/null input, native errno and
before/after descriptor counts are checked. No interface configuration changes.
A control returning an arbitrary index fails guest line 38. An initial native
run exposed a missing ioctl dispatch branch in the emulator; final runs include
that dispatch and actual host-backed lookup. These are emulator results, not
physical networking proof. The official client now stops at realpath before
constructors/JNI_OnLoad; no call by Roblox into this lookup has been observed.
