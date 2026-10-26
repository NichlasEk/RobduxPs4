# Isolated native epoll candidate

This target builds the MIT epoll-shim submodule at
18159584bb3d17e601b9315a7398ace018251bdc against native kqueue. It is deliberately
not linked into the shared Android libc provider yet. The four exports are
prefixed cordial_shim_ to prevent accidental resolution through SDK Linux
stubs. No upstream submodule files are modified.

The selected upstream code includes epoll, its registration/context machinery,
kqueue events and time helpers. Eventfd/signalfd/timerfd implementations and the
RTLD_NEXT interposer are excluded. HAVE_TIMERFD suppresses the out-of-scope
realtime-monitor thread; it is not a claim that Orbis supports timerfd.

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

Before production export: add an NDK loader fixture and Android errno/flags
translation; integrate descriptor close/fcntl/read/write ownership with the
existing eventfd registry; exercise eventfd/socket EOF/error, registration while
blocked, multiple simultaneous waiters, fd reuse, nested queues and resource
failures. None of these gates is implied by this native-only probe. The caller
still uses epoll_shim_close explicitly. No physical PS4 or gameplay proof.
Cordial MCP cannot exercise the client before relocation succeeds.
