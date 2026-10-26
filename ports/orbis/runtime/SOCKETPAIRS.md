# Local socket pairs

The provider is now registered in libc. The real client resolves socketpair and
stops at **inet_pton**, before constructors/JNI_OnLoad. Native and host fixtures
exercise real AF_UNIX pairs. This is not client startup or physical-console proof.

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

All 60 host tests pass. The final host run repeats socketpair, IP socket and
message fixtures 20 times each (60 repetitions). A host-only link wrapper
injects EIO on the second endpoint's F_SETFD. It checks both actual descriptors
are closed, output remains untouched, and errno is isolated. This wrapper is not
part of the provider or native executable. A second control clears successful
pair flags: the same NDK fixture fails at F_GETFL readback (line 18 in the expanded fixture, one completed
case). Final positive execution completes all eight cases. Logs and hashes are
under native_socketpairs in verification.json.
The previous host-only increment is retained under socketpair_host_foundation.

## Native implementation and observed corrections

The SDK libc archive has no socketpair implementation, but its libkernel import
library exports it. The independent emulator now uses actual host SO_TYPE when
adopting pair descriptors, copies outputs only after both handles exist and closes
both native endpoints if emulated handle allocation fails. The latter allocation
exception path is source-reviewed, not fault-injected; the host provider's partial
fcntl failure is separately executed as described above.

UnixSocket now queries real socket options and uses the shared NativeSocketFlags,
NativeSocketMessage and NativeSocketResult routines with the existing IP path.
This removes the old raw flag forwarding and incompatible msghdr casts. Supported
options include actual type/error, buffers and SO_TIMESTAMP. Error payloads are
converted to BSD numbers without leaking the translator's temporary errno.
Unknown options fail explicitly. Native protocol/type failures are checked directly:
EPROTONOSUPPORT=43 and ESOCKTNOSUPPORT=44, with unchanged output descriptors.

Three failures are retained as evidence:

- The first native fixture failed its SO_TYPE query (then line19, cases0).
- A new source-address test exposed the adapter treating a successful unnamed
  receive as EAFNOSUPPORT. The host before-fix log reports line 41. The adapter now
  preserves successful data and reports zero source length without changing the
  address buffer. The expanded host and native fixture verifies this behaviour.
- The first direct native protocol-error check exposed raw Linux errno 93. The
  generic kernel errno helper had not translated that network error. Network
  creation and Unix SO_ERROR now use the same network-specific mapping as IP
  sockets; direct native protocol/type checks read back 43/44.

The final fixture additionally checks unnamed getsockname/getpeername with
capacities 0..3 and canaries, SO_SNDBUF set/readback, empty receive-source addresses,
and real SCM_TIMESTAMP ancillary data on datagram pairs. The native address
bridge respects actual lengths; the Android adapter exposes only unnamed UNIX
addresses. Named/abstract addresses still require separate namespace support.

A saved native emulator removes MSG_PEEK only from Unix packet receives, leaving
creation, metadata, errors and ordinary flags intact. The identical final NDK
fixture fails the subsequent content readback (line 36, cases0); the normal
emulator completes all 8 type/flag cases. It is restored before the full regression
suite. All 51 native probes and three pair/socket/message repeats pass.
See HANDOFF.md for final suite state and verification.json for executed
artifact hashes, reports and cleanup.

SCM_RIGHTS/credentials and arbitrary outgoing ancillary data remain refused by
the Android message adapter. Complete UNIX options, native handle-allocation
faults, concurrent close/reuse, atomic flags versus fork/exec, named sockets and
physical PS4 behaviour are not established by these tests. Cordial MCP is
unavailable before relocation, requiring standalone NDK/native fixtures.

Next: inet_pton/inet_ntop address conversion. Source/import audit notes and local
SDK disassembly are in build/inet-next.md and build/inet-sdk-audit/. No proprietary
client implementation was disassembled or copied for that audit.
