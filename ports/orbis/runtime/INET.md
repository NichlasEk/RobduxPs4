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
