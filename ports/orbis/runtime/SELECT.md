# Android select

select translates Android 64-bit bitmap words and two signed 64-bit timeval
fields explicitly. It validates nfds and negative timeout fields, normalizes
nonnegative microseconds, and calls real native select. The bounded adapter
accepts nfds 0..65535; larger requests return EINVAL without reading sets.
Only the rounded-up word span for nfds is read/written; bits above nfds in the
last word are cleared on success. Bytes after that span are untouched.

Readiness is counted across sets, so a socket ready for read and write contributes
two. Input sets are retained on native failure. A monotonic deadline updates
remaining timeout, including native errors, and survives internal wakeups.
Native errno is isolated from Android errno. Dynamic bitmaps avoid assuming a
native fd_set capacity. Allocation failures return ENOMEM. Pointer accessibility,
overlapping sets, concurrent close/reuse and resource-exhaustion races are not
new supported extensions to the libc contract.

Each waiter registers its own existing message-error wake pipe. Pending deferred
socket errors contribute read/write readiness without being consumed. The pipe
is also monitored by native select; unrelated wakeups are drained and the wait
continues. Exception-only interest is not turned into read/write interest.
The fixture verifies an already-deferred receive error after the sole real packet
has been consumed. Deterministic late deferred-error injection during a blocked
select and interrupted-select timing remain unverified in this increment.

The independent Linux emulator now maps actual pipe/device descriptors, ordinary
host files and sockets, supports dynamic bitmap storage, waits even with no fds,
clears timeout outputs and recounts ready guest bits. Unsupported backends fail
explicitly. Pipe objects remain held during the wait. The SDK archive is unchanged.
No physical PS4 timing/ABI claim follows from this emulator execution.

The real NDK poll fixture checks writable pipes, delayed readable pipes with no
timeout, regular files, TCP read/write counting, urgent TCP exception readiness,
finite/no-fd timeouts and remaining time, invalid/closed descriptors, invalid
and normalized timeout fields, zero-nfds untouched sets, and an 8192-byte bitmap
with nfds 65535. Surrounding canaries and errno are checked. The old ordinary
poll and FD_SET tests remain active. MSG_OOB packet translation was added to
both the runtime and emulator after the first urgent-data test failed at line 85.

A host no-op select control returns zero and fails the first actual writable-pipe
check at line 64. The first attempted deferred-error test used sendmmsg, which
does not retain a partial-send error; that test failed at line 122. It was corrected
to exercise the existing recvmmsg deferred-error behavior, not to change sendmmsg.
These diagnostic logs remain in build/select-host-first.log and
build/select-host-expanded-tests.log.

Executed reports, exact hashes and regression scope are recorded under
native_select in verification.json. Roblox constructors,
JNI_OnLoad, gameplay and physical PS4 execution remain unverified.

Final verification: 62 host tests, 40 poll/message repetitions, no-op select
control, two native poll/select runs, two native message runs, sockets and the
actual client diagnostic pass. The client next refuses eventfd.
