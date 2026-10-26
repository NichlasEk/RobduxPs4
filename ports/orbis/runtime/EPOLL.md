# Epoll prerequisite audit

The official Android client imports epoll_create1, epoll_create, epoll_ctl and
epoll_wait. Relocation currently stops at epoll_create1. No epoll functions are
exported to Android by this port yet. An isolated native candidate now passes;
see [epoll/README.md](../epoll/README.md) for its tested scope and remaining gates. The SDK's src/linux/epoll.c deliberately returns
ENOSYS on PS4; forwarding those symbols would not supply an event queue.

PS4 libkernel exports kqueue and kevent. The standalone native
kqueue_backend_probe calls those imports with the 32-byte event structure
(ident/filter/flags/fflags/data/udata; udata offset 24). It is a prerequisite
probe, not an Android epoll implementation. It checks pipe read readiness,
partial drains, opaque tokens, EV_CLEAR transitions, write EV_ONESHOT and close.
The expanded probe now passes in the local emulator, including blocking pipe
wake, disable/enable, receipts, sequential close/reuse, user events and FD_CLOEXEC.
Three repetitions and an EV_CLEAR-removal control are recorded in
verification.json native_kqueue_io. The physical console remains untested.

## Initial emulator gaps (historical)

The initial run returned queue 0 and accepted a read registration, but reported
zero events after a successful pipe write. Its host log revealed CommonStub for
both imports: e3ce810 registers their NIDs only under libScePosix, while our SDK
imports libkernel. The local GPL patch now registers both library names.

The real posix_kevent implementation also silently discarded unsupported filters.
That path now returns -1 with native ENOTSUP (45), rather than pretending to
register a source that can never wake a waiter. The native probe must fail at
registration until the backend is implemented. Failed reports are retained as
failed reports, not transformed into a readiness PASS.

These original failed reports remain historical evidence. The current backend
is described in [KQUEUE.md](../emulator/KQUEUE.md). The original test incorrectly
tried to change an existing level filter to EV_CLEAR with EV_ADD; FreeBSD's
kern_event.c preserves registration flags. The probe now deletes the filter
before adding its edge version. This corrects a test expectation; it does not
weaken edge validation. The initial run caught this at line 50 after successful
level-read tests, and the corrected test exercises two edge transitions.

Next integrate Android epoll ownership, its packed event ABI, registration and
wait semantics using this verified native subset. Concurrent close/reuse,
registration during a blocked wait, nested queues and socket EOF/error cases
need targeted checks before claiming the adapter complete.

## Upstream adapter candidate

Audited https://github.com/jiixyj/epoll-shim at
18159584bb3d17e601b9315a7398ace018251bdc (MIT). The ignored checkout is
build/epoll-shim-audit; the exact revision is now pinned as a submodule and linked only into the
isolated candidate probe. It provides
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
