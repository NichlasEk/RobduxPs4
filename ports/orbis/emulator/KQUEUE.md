# Local Linux kqueue verifier

The cumulative patch now connects POSIX kqueue/kevent to
https://github.com/mheily/libkqueue at
46a3e130f88b0b0742575dcb01d77e336538024b. This is a Linux emulator dependency,
not a console dependency. Console binaries still import libkernel's native
kqueue/kevent. Libkqueue is statically linked into the independent emulator;
its ISC/BSD notices are retained in licenses/libkqueue-LICENSE. The source is
not vendored: the pinned build script retrieves the complete corresponding
source. Keep the dependency's source and licence with redistributed binaries.

From the Cordial root:

```sh
ports/orbis/emulator/build-libkqueue.sh
cmake -S build/emulator-fd-source -B build/emulator-fd-build \
  -DCORDIAL_KQUEUE_BUILD="$PWD/build/libkqueue-build"
cmake --build build/emulator-fd-build -j4
python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4 --probe kqueue_backend_probe
```

Apply the cumulative e3ce810 patch to the existing pinned emulator checkout
before configuring. The dependency script refuses a different revision or dirty
source. Shared libkqueue is built for its upstream tests; only libkqueue.a is
linked into shadPS4. The upstream suite passes on this host. No SDK libraries or
sibling emulator checkout are modified.

POSIX queues are owned file-table devices. Each queue translates guest fd
numbers to host pipe/socket/file descriptors, and replaces caller udata with an
internal token while inside libkqueue. Returned events restore the complete
opaque guest value. Registration receipts convert host errno to Orbis errno.
Private receipt flags do not leak into ordinary returned events. F_GETFD and
F_SETFD operate on the actual queue descriptor. Other queue fcntl operations
are explicitly unsupported. Closing a watched guest descriptor removes its
registrations before the underlying host descriptor closes; queue destruction
closes the actual libkqueue fd. GPU/Sce equeues retain their existing backend.

The wrapper permits READ, WRITE, USER and positive-millisecond TIMER filters. Other filters fail
ENOTSUP rather than being passed to a host ABI with an assumed meaning. This is
not complete kqueue emulation. Native regular-file/socket readiness paths are
present but not validated by the pipe fixture. Nesting queues, simultaneous
close/reuse races, allocation failures, calls racing queue destruction, multiple
waiters and registration while blocked require further work. The existing file
table itself returns raw pointers; this increment does not certify that broader
lifetime model. The wrapper does not hold its registry mutex over a blocking
kevent wait.

The native fixture checks exact available read bytes, repeated level readiness,
partial and complete drain, two EV_CLEAR transitions, write EV_ONESHOT, a
50 ms worker wake, disable/enable, success/error receipts, removal on close,
sequential fd reuse, user events and CLOEXEC. Three runs pass. Setting
CORDIAL_KQUEUE_IGNORE_CLEAR=1 deliberately removes edge mode from host changes;
the same test fails while the preceding level checks still pass. This control
must never be used for client verification. Graphics, eventfd, poll and client
regressions are recorded separately.

The first read test passed but the original mode-change test failed. Inspection
of FreeBSD 9 kern_event.c (registration and update around lines 1048-1125) showed
that EV_ADD does not replace existing filter mode flags. The fixture now deletes
and re-adds that filter, retaining both edge-transition checks:
https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/kern_event.c
This is source-supported behaviour, not physical PS4 proof.

## Pollable descriptor follow-up

The isolated epoll candidate exposed that libkqueue's public fd is its closure
pipe, so polling it does not report queued events. The separate tracked
libkqueue-poll-46a3e130.patch adds a private host API that duplicates the internal
epoll fd under the library's global mutex. Native emulator poll and the host
candidate poll use and close these duplicates. Build-libkqueue.sh now requires
exactly this patch, not a clean unpatched tree. This is a Linux verifier change;
console poll operates on genuine native kqueues. The upstream suite and native
kqueue regression still pass. Close/reuse races around lookup remain unverified.

## Timer prerequisite

EVFILT_TIMER (-7) now passes to real libkqueue timers with arbitrary identifiers;
only zero fflags and positive millisecond periods are accepted. This intentionally
does not certify alternate units, zero intervals, wall-clock adjustments or the
console timer resolution. FreeBSD 9 describes millisecond periods, periodic
counts and one-shot behavior:
https://man.freebsd.org/cgi/man.cgi?query=kqueue&sektion=2&manpath=FreeBSD+9.0-RELEASE
The SDK and PS4 payload headers also identify TIMER as -7. These are API/source
evidence, not physical PS4 validation.

The native fixture verifies poll readiness, a bounded 50 ms one-shot wake,
periodic count accumulation, deletion, rearming and full opaque identity/data.
CORDIAL_KQUEUE_ZERO_TIMER_COUNT=1 intentionally replaces returned timer counts
with zero; the timer assertion must fail. Final reports and hashes live under
verification.json native_kqueue_timer. Client still stops at timerfd_create.
No Android timerfd implementation is enabled by this filter change alone.

## Nested queue readiness

A child queue can now be watched with READ. HostKqueue retains an owned duplicate
of the child's internal pollable descriptor in its registration record; removal,
one-shot delivery and queue closure release that duplicate. Closing a watched
child removes its parent registrations through the existing descriptor hook.
Self-read registration and child WRITE registration are rejected. The host-only
shim verifier mirrors this translation in epoll/host_nested.cpp.

Native kqueue fstat now returns the zeroed S_IFIFO shape implemented by FreeBSD 9:
https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/kern/kern_event.c#L1526
This is explicit emulation of that metadata contract, not host close-pipe data.
The pinned libkqueue private lookup checks public/read-end pipe inode equality
under its global lock before duplicating readiness, rejecting stale fd map entries.
The exact maintained patch and upstream suite are verified by build-libkqueue.sh.

The timer-to-epoll fixture that previously failed now passes, including one-shot
rearm and pending-close cycles. This remains host/emulator evidence; general
concurrent queue destruction, deep/cyclic nesting and exact ready-event counts
are not certified. See verification.json native_timer_epoll_integration.

The same pinned patch fixes EV_ENABLE|EV_RECEIPT falling through into kn_modify
after enabling. A receipt requests acknowledgement, not another filter change.
The upstream socket disable/enable test now repeats enable with a receipt and
pre-seeded ENOENT: it fails with receipt.data=2 before the fix and passes after.
The independent native pipe disable/enable probe covers the emulator wrapper,
which always requests receipts internally. Earlier errno=0 could mask this error.
