# Local socket pairs: host foundation

The standalone socketpair provider is implemented and compiled for host and
Orbis, but is **not registered in the client**. The client still stops at
socketpair before constructors/JNI_OnLoad. The native fixture currently fails
at SO_TYPE readback; this is a recorded failure, not a native acceptance result.

## Adapter behaviour

The provider creates real AF_UNIX pairs, never TCP loopback substitutes. It
supports STREAM, DGRAM and SEQPACKET, plus the Linux UNIX RAW-to-DGRAM alias.
Protocol 0 and the Linux PF_UNIX alias 1 map to native protocol 0. These aliases
were measured with the host kernel; no claim of execution on a physical Android
device is made. Direct measurements, including actual SO_TYPE, are saved in
build/socketpairs-linux-reference.json.

Android NONBLOCK/CLOEXEC bits are translated through native fcntl on both ends.
Both requested and cleared flags are applied explicitly. A partial failure closes
both descriptors and leaves the caller's output untouched. Successful creation
clears stale message-error state for reused descriptor numbers. The pair is copied
out only after setup completes; native errno is isolated and Android errno is
set on failure. This provides output preservation even for failures where the
measured host kernel itself wrote closed descriptor numbers to its output array.

INET/INET6 pairing returns EOPNOTSUPP; other unsupported families return
EAFNOSUPPORT. Unknown type bits return EINVAL, unavailable base types return
ESOCKTNOSUPPORT, unsupported protocols return EPROTONOSUPPORT, and null output
returns EFAULT. Multiple simultaneously invalid arguments are not a complete
Linux error-precedence emulation. Flag application is not atomic with creation;
concurrent native fork/exec and descriptor exhaustion remain unverified.

## Executed host evidence

The real API26 NDK guest runs through Cordial's loader. Eight combinations cover
four requested types with flags clear and both flags set. The test verifies:

- Both descriptor flags and actual SO_TYPE/SO_ERROR, distinct endpoints and
  output canaries, successful errno preservation, and empty nonblocking reads.
- Bidirectional data through sendto/recvfrom and read/write, MSG_PEEK without
  consumption, stream partial reads and datagram/seqpacket truncation boundaries.
- Multiple iovecs through sendmsg/recvmsg, distinct queued records, and zero-length
  records followed by nonempty data for datagram and seqpacket pairs.
- Stream/seqpacket half-close, EOF, reverse traffic still working and EPIPE with
  MSG_NOSIGNAL; closing both endpoints, exact supported errors and output
  preservation. Protocol alias 1 is checked separately.

All 60 host tests and 20 socketpair repetitions pass. A host-only link wrapper
injects EIO on the second endpoint's F_SETFD. It checks both actual descriptors
are closed, output remains untouched, and errno is isolated. This wrapper is not
part of the provider or native executable. A second control clears successful
pair flags: the same NDK fixture fails at F_GETFL readback (line 17, one completed
case). Final positive execution completes all eight cases. Logs and hashes are
under socketpair_host_foundation in verification.json.

## Native gap and next work

The SDK libc archive has no socketpair implementation, but its libkernel import
library exports it. The native probe links that import and executes pair creation
and initial flags, then fails at NDK line 19 while querying SO_TYPE. Its report is
build/socketpairs-native-first.log; cleanup completed and native errno remained
isolated. No native pair data-flow result is claimed yet.

The independent emulator's UnixSocket::GetSocketOptions currently fails rather
than querying the actual descriptor. The source audit also found an uninitialised
socket_type in its adopted-descriptor constructor, untranslated BSD packet flags,
and direct BSD/host msghdr casts in UnixSocket message methods. Its existing
PosixSocket path has explicit flags and message conversion that should be shared
rather than reimplemented inconsistently. sys_socketpair must map failed host
calls to native errno and clean up partial handle allocation.

Next, fix those emulator paths, run the same final NDK fixture natively and add a
native negative control. Inspect unnamed getsockname/getpeername and option paths
before registering the provider. Named UNIX addresses, SCM_RIGHTS/credentials,
broader ancillary data, full socket options and physical PS4 behaviour are not
established by this fixture. The existing message adapter still refuses outgoing
control data. Cordial MCP is unavailable before client relocation, requiring
standalone NDK/native fixtures. Preserve native/host/physical evidence separately.
