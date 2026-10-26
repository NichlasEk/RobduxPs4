# Event counter adapter

The shared libc provider now exports eventfd. The probe obtains it from that
provider and no longer adds a test-only creation symbol. The official client
advances past eventfd and currently stops at if_nametoindex before constructors.
This is a loader milestone, not client startup or gameplay.

Central read/write/close/fcntl and fortified read/write route managed counters
through the counter API. Socket-only operations reject counters, ioctl preserves
virtual flags, and poll/select/Android looper observe real native readiness.
Other descriptors keep their existing adapters.

**Explicit unsupported operations:** fdopen, fstat, fchmod and fchown on a counter
return ENOTSUP. Failed fdopen does not own/close the descriptor; failed fstat does
not write metadata. These are deliberate compatibility limits, not Linux parity.
Native stdio would bypass managed I/O and its cookie buffering can split an eight-
byte request. Until that contract and counter inode metadata are implemented,
refusing these operations prevents exposing or modifying the transport socket.
General file-backed mmap is already refused by the mapping provider. The runtime
does not forward arbitrary Linux syscalls. Close/reuse races, signal safety and
resource-exhaustion behavior remain unverified.

The counter holds values 0..UINT64_MAX-1. Normal reads return and clear its value;
semaphore reads return one and decrement. Writes add a 64-bit value, with
UINT64_MAX refused. Nonblocking empty reads and overflowing writes return EAGAIN.
Blocking operations subscribe to private wake pipes while holding the state lock,
then wait with native poll outside that lock. This also handles a large blocked
write while the counter remains writable for a smaller write. Waiters retry after
state changes; native poll failures are translated to Android errors.

A real nonblocking local socket pair represents native readiness. One persistent
byte makes the public endpoint readable exactly when the counter is nonzero.
Only at the maximum counter value, the public send buffer is filled until EAGAIN;
draining the private endpoint restores native write readiness when space returns.
Guest I/O is intercepted and never returns these transport bytes. Both native
poll/select and the counter values are checked by the fixture. This design needs
physical PS4 backpressure validation before any hardware claim.

The public FD_CLOEXEC flag is real; its guest O_NONBLOCK/O_APPEND status is stored
separately while the backing sockets remain nonblocking. Private endpoints and
wait pipes always use CLOEXEC. The tested F_SETFL subset matches local Linux
measurements: NONBLOCK/APPEND are retained, ASYNC ignored and DIRECT refused.
Other unsupported commands/flags fail explicitly. Duplicates are not implemented.

Counter operations retain shared state across close. Close removes the public
registry entry and closes that descriptor immediately; already-held state can
outlive it without accessing a subsequently reused descriptor number. The private
endpoint is released with the last reference. Blocked-operation close races,
signal interruption, async-signal safety and resource-exhaustion failure paths
remain unverified. Mutex-backed operations are not claimed async-signal-safe.

Linux reference measurements are retained in build/eventfd-linux-reference.json
and build/eventfd-null-reference.json. Read buffers may exceed eight bytes but
writes must be exactly eight. An empty nonblocking null read returns EAGAIN;
when a value exists it is consumed before EFAULT. Other inaccessible non-null
pointers are not safely copied by this userspace foundation.

The API26 NDK fixture covers eight flag combinations, aggregation, semaphore
reads, real flag readback, zero writes, oversized/undersized buffers, invalid
values/flags, null-pointer ordering, full and partially full counters, delayed
blocking reads, overflowing blocking writes, and poll/select readiness. It
checks canaries, errno and closure of published handles. The harness compares
native open-descriptor counts in range 0..1023 before and after successful tests.
This bounded scan is not a general process-wide leak guarantee.

A host control clears only EFD_SEMAPHORE; the same fixture fails at line 36 after
one normal-counter case, with native errno preserved. SDK/emulator are unchanged.
Final reports and hashes are stored under event_counter_foundation in
verification.json.

Before production registration: integrate descriptor ownership into central
read/write/close/fcntl handling and fortified aliases; audit fstat/ioctl, socket-only and stdio
operations so the socket backing is not misreported as an ordinary socket;
verify Android looper use and failure/close behavior. Native emulator success is
not physical PS4 or Roblox startup/gameplay proof.

Final evidence: 63 host tests, 20 counter repetitions, semaphore control, two
native counter executions and matching bounded descriptor counts. All existing
native artifacts retain their previous hashes. The client diagnostic is unchanged:
eventfd is still unavailable outside the isolated probe.

## Central descriptor integration

The NDK fixture calls the actual libc descriptor providers, with no probe-local
read/write/close/fcntl replacements. It also verifies fortified counter I/O and
an unrelated stream socket through the same fortified aliases. The diagnostic
CORDIAL_EVENT_RAW_CHECKED_READ control replaces only __read_chk with raw native
read: the fixture fails at line 67 after eight flag cases, detecting exposure of
the readiness byte instead of the counter value. The deliberately failed fixture
exits before closing that final counter; its descriptor counts are not a leak
assertion. Positive fixtures must retain matching before/after descriptor counts.

That increment did not publish eventfd to the client. Backing socket metadata,
socket-only operations, ioctl and stdio were outstanding at that point. It does not prove
async-signal safety, close/reuse races, Android looper behavior or physical PS4
execution. Earlier foundation reports/hashes describe the earlier binaries.

## Socket and ioctl ownership

All exported socket descriptor operations (including sendmsg/recvmsg and batched
messages) reject a counter with Android ENOTSOCK before reaching its backing
socket. Ordinary descriptors still reach the existing socket providers. Fortified
sendto retains its bounds check before reaching the guarded send path. This does
not claim exhaustive error ordering when several arguments are invalid.

Counter FIONBIO changes the virtual NONBLOCK flag and preserves APPEND, leaving
both native socket endpoints permanently nonblocking. FIOCLEX/FIONCLEX change the
real public descriptor flag. FIONREAD, terminal and unknown requests return ENOTTY
without accessing a pointer or leaking readiness-byte counts. Unknown/no-argument
requests do not fetch a variadic argument. Null FIONBIO returns EFAULT.

The same ownership fixture passes on native Linux eventfd as a reference. The NDK
fixture verifies rejected socket calls, counter values/readiness after rejection,
flags and continued I/O. A control replacing only getsockopt with raw native
getsockopt fails at line 103: it exposes the backing socket type. Native errno is
preserved. Positive host/native descriptor counts must match before/after.
Close/reuse races remain unverified, including the ownership lookup boundary.
Metadata, stdio, Android looper and resource-exhaustion validation remain open.

## File operations and Android looper

Managed lseek now follows measured Linux eventfd behavior: whence 0..4 returns
zero without changing the counter, including negative offsets; invalid whence
returns EINVAL. Valid-offset pread/pwrite return ESPIPE, negative offsets remain
EINVAL, and fsync/ftruncate return EINVAL. These operations never reach the
transport socket. The Linux reference retains the original counter after all
these calls. Concurrent close/reuse is still outside the verified scope.

The counter fixture now links against the NDK libandroid contract and loads the
real android_symbols provider. A dedicated guest thread prepares a looper,
registers an empty counter and checks timeout; a delayed writer then wakes its
input registration. Draining clears input readiness. Output readiness disappears
at UINT64_MAX-1 and returns after draining. A callback reads the counter and
returns zero to unregister itself. Thread exit releases looper wake pipes before
the outer descriptor-count check. Twenty host repetitions and two native counter
runs exercise this lifecycle. Ordinary descriptor and looper probes also run.

Two controls fail: replacing lseek with raw native socket lseek fails at line 163
(and changes host errno); hiding ALooper output events fails at line 147. Both
controls are probe-only and deliberately exit before the final counter cleanup.
At that stage, production eventfd was unregistered pending metadata/stdio
ownership. The export increment above establishes explicit unsupported boundaries; async-signal safety, close/reuse and exhaustion still need work.

## Production export verification

The NDK fixture now includes the production stdio provider and checks ENOTSUP for
counter metadata/permission/ownership and fdopen requests. It verifies metadata
output is untouched and reads the original count after failed stream conversion.
Replacing only fdopen with the raw native function makes the test fail at line
189. The real client is checked twice at the newly observed if_nametoindex refusal.
No counter creation/use by Roblox has been observed: relocation still fails first.
The counter's runtime behavior is proved by the NDK fixture, not by that client
load diagnostic. Full counter stdio and inode metadata remain outstanding work.
