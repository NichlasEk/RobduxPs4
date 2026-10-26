# Android socket message I/O

The provider exports sendmsg, recvmsg, sendmmsg and recvmmsg. It translates
Android's 56-byte msghdr and 64-byte mmsghdr into the raw 48-byte Orbis message
record. iovec entries retain their 16-byte x86-64 layout; counts above 1024 and
payload totals above INT_MAX fail with EMSGSIZE. IPv4/IPv6 addresses use the
existing bounded conversion, including short output buffers and full required
address lengths. Native errno is preserved independently of Android errno.

Native scatter/gather I/O performs the transfer. PEEK, DONTWAIT, untimed WAITALL
and NOSIGNAL are translated explicitly; receive output maps TRUNC, CTRUNC, EOR
and OOB. Unsupported input flags fail with ENOTSUP. This is not an implementation
of input MSG_TRUNC, ERRQUEUE, CMSG_CLOEXEC or outgoing control messages.
Unnamed AF_UNIX pairs support message traffic; see [socketpairs](SOCKETPAIRS.md).
Named UNIX sockets and descriptor/credential passing remain unsupported.

SO_TIMESTAMP enables real receive timestamps. The adapter captures native
controls before copying Android headers and timeval payloads into the caller's
bounded buffer. Short buffers return CTRUNC, including partial headers/payloads
only where Android permits them; the fixture covers every capacity from 0 to 40.
Only SCM_TIMESTAMP is accepted. Unexpected native control types fail rather
than being silently discarded; that failure occurs after consuming the packet.
Control capacities above 64 KiB are refused with ENOBUFS.

The native ancillary record is **INFERRED for physical PS4** from the public
[FreeBSD 9 socket ABI](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/sys/socket.h):
12-byte cmsghdr, payload aligned to 8 bytes, SOL_SOCKET 65535, SCM_TIMESTAMP 2.
The SDK's musl-style msghdr is not the raw libkernel layout. Its sendmsg/recvmsg
archive members provide no translation. Emulator execution establishes our
independent translation path, not the physical console ABI.

## Batches and waiting

sendmmsg returns the completed prefix, leaves remaining lengths untouched and
clamps the count to 1024. recvmmsg preserves each successful length, turns
WAITFORONE into nonblocking reception after the first message, and observes
O_NONBLOCK even when a timeout is supplied. Zero-timeout reception checks the
deadline after the first queued message. Invalid descriptors and descriptors
that are not sockets are distinguished, including zero-count calls.

Timed reception uses a monotonic deadline and native poll. It deliberately
bounds an empty wait instead of reproducing the documented
[Linux recvmmsg timeout hang](https://man7.org/linux/man-pages/man2/recvmmsg.2.html).
It updates the remaining timeout even on a zero-message timeout; Linux's copyback
behaviour differs here. Timed MSG_WAITALL is explicitly unsupported until an
accumulating stream path exists. Signals are not fault-injected in this fixture.

After a partially successful receive, a subsequent non-EAGAIN error is retained
for recvmsg, recvfrom, read, recvmmsg (even count zero), or SO_ERROR to consume.
close/fclose and newly created sockets clear that descriptor's state. Native
poll cannot see this compatibility-layer error, so each waiting poll owns a
nonblocking pipe subscription. Deferred errors signal every matching waiter;
POLLERR is returned even when not requested. Subscription teardown and
notification share a mutex. Invalid guest descriptors are captured before pipe
allocation so a reused internal descriptor cannot hide POLLNVAL. Each waiting
poll currently costs two native descriptors and reserves one poll entry
(guest count limit 65535); this is a correctness-oriented
implementation, without a measured performance claim.

## Independent emulator corrections

The GPL patch registers the raw libkernel sendmsg/recvmsg imports, fixes sendmsg's
signed 64-bit return and translates Orbis records into host Linux records instead
of casting incompatible structures. Real host sendmsg/recvmsg and SO_TIMESTAMP
provide the data. Valid non-socket descriptors return ENOTSOCK rather than EBADF.
The original emulator and installed SDK remain untouched. The UnixSocket message
implementation is outside this patch's tested scope; no SCM_RIGHTS claim follows.

## Verification

The NDK fixture sends real UDP scatter/gather data over IPv4 and IPv6. It checks
peek/truncation, bounded address/control writes, timestamps, empty datagrams,
partial batches, unchanged remainder lengths, deadlines, delayed delivery,
nonblocking descriptors, deferred-error consumers, descriptor reuse and two
simultaneous poll waiters with no requested events. Each waiter must receive
POLLERR promptly. These tests do not establish TCP WAITALL or physical PS4
behaviour. Cordial MCP is unavailable before client relocation, requiring this
standalone fixture loaded by the real Bionic linker.

The host drop-wakeup control fails the waiting-thread assertion; pretending a
send succeeded without sending a packet fails the bounded readability check.
The saved pre-message emulator is retained as a separate ABI/import control.
Final reports and executed artifact hashes belong in verification.json; earlier
messages-native-* and messages-wake-native reports are incremental diagnostics.
The actual client advances to missing sscanf before constructors/JNI_OnLoad.
There is still no client startup, login, gameplay or physical PS4 proof.


Final evidence: all 45 native probes, three native repetitions, 54 host tests
and 20 message plus 20 poll host repetitions pass. The saved pre-message
emulator fails at fixture line 123 with the same final eboot and guest library.
The drop-wakeup and fake-send host controls fail at lines 112 and 25 respectively.
Cargo release and 1885 active Rust tests pass (38 ignored). All 20 descriptor
lock readbacks and mode-2 GL/EGL/window readbacks remain verified. The separate
report reconciler checks artifacts against executed hashes before updating
verification.json; earlier feature sections retain their historical evidence.
