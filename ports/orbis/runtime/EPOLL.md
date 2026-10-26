# Epoll prerequisite audit

The official Android client imports epoll_create1, epoll_create, epoll_ctl and
epoll_wait. Relocation currently stops at epoll_create1. No epoll functions are
exported by this port yet. The SDK's src/linux/epoll.c deliberately returns
ENOSYS on PS4; forwarding those symbols would not supply an event queue.

PS4 libkernel exports kqueue and kevent. The standalone native
kqueue_backend_probe calls those imports with the 32-byte event structure
(ident/filter/flags/fflags/data/udata; udata offset 24). It is a prerequisite
probe, not an Android epoll implementation. It checks pipe read readiness,
partial drains, opaque tokens, EV_CLEAR transitions, write EV_ONESHOT and close.
**The later branches have not run successfully:** the current emulator fails
at registration. Do not interpret compilation as proof of these behaviours.

## Observed emulator gaps

The initial run returned queue 0 and accepted a read registration, but reported
zero events after a successful pipe write. Its host log revealed CommonStub for
both imports: e3ce810 registers their NIDs only under libScePosix, while our SDK
imports libkernel. The local GPL patch now registers both library names.

The real posix_kevent implementation also silently discarded unsupported filters.
That path now returns -1 with native ENOTSUP (45), rather than pretending to
register a source that can never wake a waiter. The native probe must fail at
registration until the backend is implemented. Failed reports are retained as
failed reports, not transformed into a readiness PASS.

Next implement real native read/write filter semantics in the emulator, with
native descriptor ownership, EV_CLEAR, EV_ONESHOT, deletion, close/reuse and
wake-on-registration. Keep existing GPU/user/timer queues working. The same
probe should then pass without changing its expected result. Only after that
can an Android epoll adapter be verified against the actual native backend.
Physical PS4 kqueue behaviour is still unverified.

## Upstream adapter candidate

Audited https://github.com/jiixyj/epoll-shim at
18159584bb3d17e601b9315a7398ace018251bdc (MIT). The ignored checkout is
build/epoll-shim-audit; no upstream code is vendored or linked yet. It provides
kqueue-based epoll with edge/one-shot logic and file-description bookkeeping.
Its poll-only fallback explicitly lacks edge-triggering support. Blindly
replacing epoll with our poll wrapper would preserve that gap.

Porting requires explicit native feature selection: the PS4 SDK declares some
Linux APIs that only fail ENOSYS, so configure's symbol-existence checks cannot
establish runtime availability. The adapter's close/read/write/fcntl ownership
must be integrated with our descriptor and eventfd registries. Do not interpose
unbounded RTLD_NEXT calls or replace working guest eventfd blindly. Android's
packed 12-byte epoll_event ABI must be handled independently of host/native
headers, and native/guest errno remain separate.

The upstream Linux build uses system epoll, not its kqueue implementation.
112 selected epoll/pipe/socketpair cases were run as a Linux reference:
104 passed, four skipped, four failed. The failures are two duplicated invalid
argument/error-precedence cases (EBADF observed where the old tests expect
EINVAL). Keep those results; do not modify the port merely to satisfy that
different error-precedence expectation. No Linux result proves PS4 compatibility. Logs:
build/epoll-reference-tests.log, build/epoll-shim-{configure,build}.log.

Cordial MCP cannot inspect a client that still fails relocation. This standalone
backend probe is necessary to distinguish missing native readiness from missing
Android registration/ABI translation before startup.
