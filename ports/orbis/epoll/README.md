# Native epoll backend and Android provider

This target builds the MIT epoll-shim submodule at
18159584bb3d17e601b9315a7398ace018251bdc against native kqueue. It now backs the
shared Android libc provider. The four internal native exports are
prefixed cordial_shim_ to prevent accidental resolution through SDK Linux
stubs. No upstream submodule files are modified. The narrow close-callback.patch is
applied with zero fuzz to a build-local copy of epoll_shim_ctx.c. Configuration
fails if the patch no longer applies.

Current integration: libc registers the four Android epoll entry points and
shim-aware close, and links the ownership/stdio bridge for all callers. The NDK
fixture uses those shared exports. F_GETFL/F_SETFL records O_APPEND/O_NONBLOCK
under the descriptor mutex with O_RDWR access; FD_CLOEXEC remains native state.
O_DIRECT fails EINVAL. Unsupported status flags fail ENOTSUP. The official client
now stops at glBindRenderbuffer, still before constructors/JNI_OnLoad. Timer evidence:
verification.json android_timer_shared_export; current client evidence is
android_property_lookup. The increment notes below retain
historical isolated-stage scope; current integration does not imply physical PS4
proof or complete concurrent close/reuse, nested-queue or synthetic-error support.

The selected upstream code includes epoll, its registration/context machinery,
kqueue events and time helpers. Eventfd/signalfd implementations and the RTLD_NEXT interposer are excluded.
Internal monotonic timerfd code now builds with the restricted adaptation below.
HAVE_TIMERFD suppresses the upstream realtime-monitor thread; it is not a claim
of native kernel timerfd or wall-clock adjustment support.

OpenOrbis-specific headers provide the audited 32-byte native kevent layout and
common READ/WRITE/USER flags. The compiler's FreeBSD define is suppressed within
this target because the SDK userspace is musl and supplies neither Capsicum nor
FreeBSD pthread extensions. CLOCK_MONOTONIC is corrected to native ID 4, and
FIONREAD/FIONBIO use BSD ioctl request numbers. Direct wrappers call native
I/O, translate poll's differing band bits, and reject unsupported masks. PPOLL
with a signal mask fails ENOTSUP; an atomic signal wait is not simulated.

The upstream semaphore-based RWLock is replaced by a mutex/condition lock with
writer preference and atomic write-to-read downgrade under its mutex. SDK ksem
imports are not an audited primitive here. Four concurrent workers execute 64
independent create/register/wait/close cycles, exercising the global context
lock. Cancellation, owner death and fairness are not certified.

The host build also runs the actual kqueue-based adapter, not Linux epoll as a
substitute. Build the pinned host dependency first:

```sh
ports/orbis/emulator/build-libkqueue.sh
cmake --build build/orbis-loader-host -j4
ctest --test-dir build/orbis-loader-host -R native_epoll_candidate --output-on-failure
```

Libkqueue's public fd is its close-notification pipe, not a pollable event queue.
The new, separate libkqueue-poll-46a3e130.patch exposes a private host-only API
that duplicates its internal epoll descriptor under the library's global lock.
The caller owns/closes that duplicate after poll. The host direct wrapper and
emulator's native poll translation use it; the console uses actual BSD queue
readiness. The build script applies/verifies the exact patch and refuses other
source changes. The upstream host suite still passes. Concurrent close/reuse
around descriptor lookup remains outside the verified scope.

The 12-byte packed event/token layout is checked across the native C ABI with
high-bit 64-bit data and output canaries. The fixture covers create flags,
CLOEXEC, duplicate registration, level/partial drain, MOD to edge, two edges,
one-shot/rearm, delayed writer wake, timed wait, delete errors and closure.
The edge-removal control is a link-wrapped ctl call: host uses
CORDIAL_EPOLL_FORCE_LEVEL=1, native runner uses --epoll-force-level to stage a
hashed file. Host environment variables alone do not reach native getenv.

Evidence: 66 host tests, 20 candidate repetitions and eight native reports:
three candidate repetitions, the expected failing control, kqueue/eventfd/GPU
regressions and client diagnostic. Reports/hashes are in verification.json
native_epoll_candidate. The client still stops at epoll_create1.

## Android bridge (isolated)

runtime/epoll_android.cpp and the NDK epoll_guest.c fixture now exercise this
adapter through the Bionic loader. The probe overrides epoll and close locally;
production libc has no epoll exports yet. Android CLOEXEC is translated and set
explicitly (host libkqueue otherwise sets it by default). Error returns update
only guest errno. The native close hook removes managed eventfd ownership before
closing; standalone native tests retain plain close through its weak default.

The guest tests packed records/high-bit data/canaries, level/edge/one-shot, socket
half-close/RDHUP/EOF/full HUP, delayed eventfd wake, draining, watched close and
sequential descriptor reuse. The native run exposed an unresolved SDK _fstat
alias; the independent emulator patch now connects it to actual POSIX fstat.
Pipe/PTY device metadata now comes from actual host fstat with native layout
translation; the old base-device method rejected it.
The negative control corrupts returned data and must fail the guest assertion:

```sh
ctest --test-dir build/orbis-loader-host -R android_epoll_candidate --output-on-failure
python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe epoll_probe
python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe epoll_probe --epoll-bad-data
```

Final evidence is in verification.json android_epoll_candidate. The prior
native_epoll_candidate section retains historical hashes and results.

Before production export: centralize descriptor ownership including fclose and
queue fcntl/read/write operations; audit synthetic socket pending errors,
registration while blocked, multiple waiters, concurrent close/reuse, nested
queues and resource failures. Combined-invalid-argument error precedence and
non-null invalid pointers are not certified. Unsupported event flags fail
ENOTSUP. No physical PS4 or gameplay proof. Cordial MCP cannot exercise the
client before relocation succeeds.

## Watched FILE closure

The stdio provider has a weak native fclose hook, used only after translating
legacy FILE identities. Linking the Android epoll bridge replaces it with
cordial_epoll_close_with: upstream registration removal and ownership locks
surround one supplied close callback. The default close path still invokes
real_close and its managed eventfd hook. The extension is a local patch to the
MIT source, with the pinned submodule kept pristine.

The NDK probe now loads actual stdio symbols and checks a buffered socket
stream's flush, peer EOF, EBADF after closure, exact descriptor-number reuse,
and fresh registration. A saturated nonblocking socket checks failed flush
(EAGAIN) still closes and removes the watch. The independent emulator needed
real socket writev for native stdio; it previously fell through to file I/O.

Evidence: verification.json android_epoll_stream_close. This remains isolated.
The former blocking-flush lock cycle is addressed below. Queue fdopen/I/O
semantics, simultaneous operations and synthetic socket errors remain open. No claim of general thread-safe FILE ownership
or physical-console behavior follows from these sequential tests.

## Blocking flush ordering

The bridge now calls fflush before acquiring shim ownership locks, then purges
buffers before the callback invokes native fclose. Purging prevents a second
write attempt under the epoll locks after a failed flush. The first flush error
is returned even though removal and close still run. This is internal native
stdio handling, not a new Android stdio export. Both glibc and the installed
OpenOrbis SDK provide __fpurge; the audited SDK implementation clears read/write
buffer pointers. Callers must exclude concurrent access to a FILE being closed.

A two-thread NDK fixture saturates a socket, restores blocking mode, and starts
fclose with pending output. The peer creates/closes an epoll queue before
reading. Previously the close held the lock needed by the peer: the pre-change
host run timed out at 15 seconds. The fixed run receives exactly the filled
bytes plus the final buffered byte and completes. Existing nonblocking EAGAIN,
EOF and exact descriptor reuse checks remain. Evidence is recorded separately
under verification.json android_epoll_flush_order. General concurrent queue
close/reuse, cancellation, and simultaneous operations are not certified.

## Descriptor boundaries

ownership.c queries/refcounts the upstream registry and releases the reference
without changing errno. Only epoll descriptors are built into this registry;
the runtime's separate eventfd implementation is not compiled from epoll-shim.
When the isolated bridge is linked it overrides the weak false ownership query
used by the shared descriptor, stdio and stat providers. read/write, positioned
I/O, seek, truncate and fsync follow the tested anonymous-inode boundaries;
fdopen and fstat explicitly refuse ENOTSUP rather than exposing backing kqueue
metadata. The NDK fixture checks those provider paths. This is not a complete
file-description lifetime guard across concurrent close/reuse. Queue fcntl and
other fd-only operations still require review before production exports.
Evidence: verification.json android_epoll_descriptor_boundaries.

## Internal monotonic timer candidate

Build-local timer-monotonic.patch adapts pinned timerfd.c/timerfd_ctx.c without
modifying the submodule. REALTIME creation returns ENOTSUP; other unsupported
clock ids return EINVAL. The clock-step query returns ENOTSUP, and the monitor
boundary aborts if a nonzero subscription escapes the monotonic-only guard.
Both host and Orbis use the millisecond fallback and minimum 1 ms kevent quirk.
O_NONBLOCK remains logical read state, avoiding unsupported native kqueue status
changes. This is not an Android timerfd export.

The native candidate tests count reads, periodic accumulation, gettime/disarm,
relative and expired absolute deadlines, blocking/nonblocking behavior, flags,
errno and exact epoll-kind discrimination. The latter uses epoll_impl.c to
include the pinned source and compare its private vtable; no duplicate fd registry
is introduced. CORDIAL_TIMER_DROP_INTERVAL (host) or --timer-drop-interval (native
runner) removes the period and must fail the accumulated-count check.

The separately built timer_epoll_probe originally failed at nested queue
readiness/metadata. The follow-up below fixes that observed failure and enables
the test in CTest; historical failure reports are retained. Standalone timer
success alone was not treated as evidence that Android client timer waits work.
Evidence and limitations: verification.json native_monotonic_timer.

## Nested queue verifier support

Host-only host_nested.cpp translates native queue metadata/ioctl behavior and
nested read-filter registrations for libkqueue. Each nested watch owns a duplicate
of the child's real readiness fd, retains caller identity/udata, and releases the
duplicate when removed or closed. Blocking kevent runs outside its watch mutex.
Direct close first removes affected watch records. The console path continues to
use native kqueue/kevent; the emulator has equivalent translation in HostKqueue.
The private libkqueue lookup also validates pipe inode identity before returning
a duplicate, because its close monitor removes old map entries asynchronously.

The formerly failing timer_epoll_probe now tests level readiness until read,
one-shot/rearm, periodic count reads, disarm, pending close and sixteen repeated
lifecycles; it is enabled as native_timer_epoll in CTest. Evidence is recorded in
verification.json native_timer_epoll_integration. This does not certify arbitrary
cyclic/deep nesting, simultaneous close/reuse, allocation failures or exact pending
child-event counts. Android timerfd exports remain a separate next step.

## Shared Android timer provider

The shared libc table now exports timerfd_create, timerfd_settime and
timerfd_gettime using the monotonic backend. Android clock/flag values and errno
are translated; time structure layout is checked. Settime snapshots new input
before optional old-value copyback. REALTIME, BOOTTIME and alarm clocks fail
ENOTSUP, unknown clock ids fail EINVAL.

Timers have distinct exact-vtable ownership. Shared read consumes expiration
counts, status fcntl/FIONBIO operate on logical flags, and close removes watches.
Write/positioned I/O, stat/stdio and ownership operations cannot accidentally act
on the underlying kqueue. Poll and managed select preserve queue readiness;
select retains per-set return counts with mixed sockets and timers. Managed
select rounds positive waits upward to milliseconds. Concurrent descriptor
closure/reuse and invalid non-null guest memory remain unverified.

The Android-compiled timer_guest.c runs through the real Bionic loader in
epoll_probe. --timer-drop-interval also applies to this probe, intercepting the
registered Android settime function; its periodic-count assertion must fail.
Evidence: verification.json android_timer_shared_export. Internal probe markers
now say internal backend, since the production provider exports timerfd too.
