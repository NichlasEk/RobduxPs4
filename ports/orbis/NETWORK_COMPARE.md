# Physical network comparison

`network_compare_probe.c` tests public network endpoints without loading Roblox,
reading sessions, submitting credentials, or disabling TLS verification. The
Linux MCP cannot exercise the physical console's POSIX versus sceNet boundary,
so this native harness is necessary.

Configure the existing Orbis build with `-DCORDIAL_NETWORK_PROBE=ON` and build
`client_probe`. This opt-in adds the diagnostic and SceHttp/SceSsl dependencies;
normal builds must use `-DCORDIAL_NETWORK_PROBE=OFF`. The standalone target also
builds, but has not successfully started on hardware.

The physical test uses a copy of the complete known-working weekend package
stage, replacing only eboot and adding `client-network-probe` plus
`network-targets.txt`. The latter contains a LAN IPv4 address, LAN TCP port, and
independently resolved public `auth.roblox.com` IPv4 address, separated by spaces.
The marker selects the diagnostic before menu/client startup. Keep the exact
known-working package for restoration and preserve all data directories.
Minimal packages were not a valid control: without sce_module they stalled;
adding those modules alone produced launch result 0x80f00101. The complete stage
successfully ran the diagnostic. The exact remaining packaging dependency is
not yet isolated.

The LAN service must echo the exact 16 bytes `ROBDUX-NET-TEST\0`, and accept
connections only from the console. Start it after install/readback verification;
otherwise it can expire before the test runs. Each backend also attempts a
nonblocking TCP connection to the public address on port 443. These are separate
from the DNS and HTTPS HEAD tests. A TCP success does not prove TLS or login.

Results are written to `/data/cordial-network-compare-v7.log`. No response body,
password, cookie, token, or Quick Sign In code is logged. Socket waits are five
seconds; native DNS uses 3000000 microseconds as UT99 does. The initial diagnostic
incorrectly used 2 microseconds: its native DNS EINVAL is invalid evidence of a
resolver defect.

UT99 references (read only): `tools/orbis/native_socket_backend.c` for native
nonblocking option 0x1200 and 24-byte epoll events; and
`platform/network/browser_socket.cpp` for resolver pool and timeout handling.

## 2026-11-21 measured result

Two physical runs reproduced POSIX `fcntl(F_SETFL, O_NONBLOCK)` EACCES and
`getaddrinfo` EAI_SYSTEM/errno 13. Native sceNet passed LAN echo and public TCP
on port 443 in both runs. With the corrected timeout, native DNS succeeded;
SceHttp/SceSsl HEAD to `https://auth.roblox.com/` returned HTTP 404 with send_rc=0
and default certificate checks. This establishes DNS/TCP/TLS reachability using
the native stack. It does not establish Roblox/BoringSSL login compatibility.
See HANDOFF.md for exact package hashes and private evidence locations.
