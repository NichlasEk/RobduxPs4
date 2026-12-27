# Physical network comparison

`network_compare_probe.c` tests public network endpoints without loading Roblox,
reading sessions, submitting credentials, or disabling TLS verification. The
Linux MCP cannot exercise the physical console's POSIX versus sceNet boundary,
so this native harness is necessary.

Configure the existing Orbis build with `-DCORDIAL_NETWORK_PROBE=ON` and build
`client_probe` to add the diagnostic. Keep this option off for normal builds.
The launcher also uses SceHttp and SceSsl for
[runtime release notices](package/README.md#runtime-release-notices).
The standalone target also builds, but has not successfully started on hardware.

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

The current integrated probe writes `/data/cordial-network-compare-native-v5.log`
(the original baseline used `/data/cordial-network-compare-v7.log`). No response body,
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

## Native client integration

The Orbis loader now links `runtime/native_network.c` and `native_resolver.c`.
Internet sockets and mixed poll route through sceNet. File/pipe fds retain the
existing libc path. Native socket and kqueue close-on-exec flags are logical
runtime state: this port has no guest fork/exec/dup implementation. Unsupported
fcntl duplication is rejected. Closing a tracked fd clears its tag before reuse.

Named DNS uses sceNetResolver with a 3000000us timeout and returns IPv4. Numeric
address parsing and service parsing remain in the SDK; numeric IPv6 is not
fabricated from an IPv4 response. Owned addrinfo lists support both full and
suffix freeing, allocation failure cleanup and canonical names. Legacy
gethostbyname_r honors buffer alignment, ERANGE and resolver error reporting.

Physical 0.33, 0.34 and 0.35 tests separated socket flag failure, SDK DNS failure,
and kqueue fcntl failure. With all three adaptations, 0.35 passes actual epoll
create/control/wait (including the opaque event data), socket/pipe poll, LAN echo,
public TCP, getaddrinfo and HTTPS. Full client authentication remains a separate
check. Linux behavior is unchanged; the 12 host regression tests pass.

Run `python3 ports/orbis/runtime/test-native-network.py --sanitize` for host
contract tests with mocked sceNet calls and real host fds. These verify ownership,
queue flags, error translation, timeouts, duplicate entries, mixed waits and DNS
allocation/buffer boundaries with ASan/UBSan; they are not hardware evidence.

Normal builds keep CORDIAL_NETWORK_PROBE=OFF. Bounded metadata is recorded in
`/data/cordial-native-network.log`: PID, operation, return value/byte count and
error only. No addresses, query strings, headers, bodies, credentials or codes
are recorded. Both the diagnostic and normal package preserve the existing
shader cache and the zero (disabled) client observation timer.

### Internal wake pipe failure (physical 0.39 probe)

Testing only native `poll` missed a failure in the Android provider's wake-pipe
setup. The extended probe invokes the same `cordial::poll_symbols()` entry as
the loaded client. On physical firmware 9.60, both LAN and WAN paths gave
Android poll -1/EINVAL while native readiness, SO_ERROR=0 and LAN echo passed.
The bounded trace isolated `pipe=0`, `F_GETFL=2`, `F_SETFL=0`, then
`F_SETFD(FD_CLOEXEC)=-1/EINVAL`. This is a local provider failure, not an HTTP
response or a claim about authentication. A ShellCore-only pipe test did not
reproduce the rejection; use the actual title's guest-provider result.

`create_wake_pipe` now creates nonblocking private wake pipes without requesting
CLOEXEC on Orbis, where this port has no fork/exec provider. This applies only to
internal waiters (message readiness, event-counter waiting and the pipe looper
backend); guest-visible `fcntl` is unchanged and never reports fake success.
Linux retains real CLOEXEC. Both ends are closed on setup failure, preserving
errno, and existing owners close them after the wait. Supporting exec in the
future would require revisiting descriptor inheritance first.

`wake_pipe_host` and `wake_pipe_orbis` test real host pipes, an injected Orbis
CLOEXEC rejection, readability/nonblocking behavior, all setup failure steps,
no leaked descriptors and errno preservation. Existing message, poll, looper
and event-counter tests also pass. Normal client 0.40 includes this fix plus
the complete shader-cache fix; physical authentication still needs retesting.
The Linux MCP cannot exercise these physical Orbis syscalls, so the existing
native probe is the hardware verification path.

Physical normal 0.40 subsequently reaches the native readiness path from guest
poll: private pipe creation/GETFL/SETFL pass, and the first 16 bounded poll
returns are 0/timeouts without EINVAL. This verifies removal of that setup
failure in the real client. It is not a completed connection or authentication
result; shader startup was still in progress and no send/recv was observed in
that sample.

The v5 probe compares sixteen timeout-zero polls on an already connected socket
through both the native wrapper and Android provider. It also opens/connects a
public TCP socket through the actual Android provider before waiting. These
cover boundaries bypassed by the earlier direct-native diagnostic.

Bounded runtime metadata separates positive readiness and failures from idle
polls so initial timeouts cannot consume their trace allowance. It adds poll
interest/timeout, socket family/type, destination port and IPv4 category only:
1 loopback, 2 private, 3 zero-prefix, 4 other. No destination address is logged.

Physical 0.41 passes the v5 probe: both LAN and WAN give 16/16 immediate
readiness through both wrappers with no errors. Actual Android socket/connect/
poll reaches write readiness and SO_ERROR=0; both fixed-byte echoes, DNS and
certificate-checked SceHttp HEAD pass. This rules out the timeout-zero hypothesis
for the 0.40 Quick Sign In stall. The real client still needs its next trace;
public reachability through the probe is not authentication evidence.

Physical 0.44 extended the same v5 probe with Android local wake descriptors.
Guest socketpair with nonblocking and close-on-exec flags returned EINVAL.
Guest eventfd returned EACCES: creation of its backing socketpair succeeded
and F_SETFL(O_NONBLOCK) failed. Both echoes, immediate readiness, public TCP,
DNS and certificate-checked HTTPS still passed. This narrows the next tests
to local provider setup. Quick Sign In itself was not exercised by the probe.

Three follow-up hardware controls tested nonblocking setup for wake sockets.
0.45 reached BSD FIONBIO and received native EACCES. 0.47 tried the BSD
socketpair creation flag values and received EPROTONOSUPPORT. 0.49 used
sceNetSetsockopt SO_NBIO and BSD close-on-exec ioctls. Its actual guest eventfd
passed poll, drain, EAGAIN on empty and rearm. The guest socketpair was created
but did not pass the combined flag and byte-exchange check, so the ordinary
0.51 carries only the eventfd change. On physical PS4 the user confirmed
Quick Sign In displayed a code and completed sign-in after phone approval.
The client's bounded trace shows eventfd creation, DNS success, successful
public port-443 TCP connection and data transfer. The approval-to-sign-in
transition was slow and not timed.
