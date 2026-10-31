# Android looper on native pipes and poll

`looper.cpp` implements ALooper_prepare/forThread/acquire/release/addFd/removeFd/
wake/pollOnce. The provider is part of the existing virtual libandroid.so table.
This is a native C++ implementation; it does not link the Linux/Rust epoll loop.

Each preparing thread owns one reference through a native pthread key destructor.
Prepare returns that borrowed reference; acquire/release manage additional
references, including references transferred to another thread. Final release
closes both private pipe ends and deletes the looper. Thread exit drops the
thread-owned reference. The primary native process-exit path need not run pthread
key destructors; reclaiming its resources at process termination is distinct from
the repeated worker-thread lifecycle tested here.

A private nonblocking, close-on-exec pipe wakes poll. A full pipe already contains
a pending wake, so EAGAIN on writing a wake is coalesced rather than blocking.
Poll waits on that pipe and a snapshot of registered descriptors. Notifications
carry generation IDs; removing or replacing a registration invalidates pending
results, and a callback returning zero removes only its own generation. Callbacks
run outside the registration mutex and can replace their own registration.
Descriptors supplied by callers remain caller-owned after removeFd.

Callbacks receive Android input/output/error/hangup/invalid bits converted from
native poll flags. Callback-less registrations require ALLOW_NON_CALLBACKS and a
nonnegative identifier. PollOnce returns a pending identifier, CALLBACK, WAKE,
TIMEOUT or ERROR as appropriate. Native errno is isolated from the guest's TLS
errno. Allocation and native primitive errors are reported, not hidden by fake
readiness. Allocation-failure branches are not fault-injected yet.

The polling thread is the thread which prepared the looper. Cross-thread wake and
explicit reference transfer are tested. Callback removal may race with a callback
already selected for execution; callers must keep callback data valid during that
race. Simultaneously closing/reusing an fd while another thread is inside poll is
not verified. ALooper_pollAll, Android message queues, Java/GameActivity wiring,
window events, network-socket behavior and physical PS4 are separate gates.

## Native and emulator prerequisites

OpenOrbis's poll.lo and pipe.lo are empty archive members; the executable imports
actual libkernel poll/pipe (NIDs ku7D4q1Y9PI and -Jp7F+pXxNg). The pinned emulator
previously had neither binding. The independent cumulative emulator patch now:

- Creates real host pipe endpoints as owned device objects; destruction closes
  their native descriptors. Existing read/write/close paths operate on those
  devices, and fcntl translates nonblocking and descriptor flags.
- Maps poll arrays to real host pipe, file or socket descriptors, translates the
  common IN/PRI/OUT/ERR/HUP/NVAL bits and returns the actual number of ready entries.
  Negative fds are ignored, invalid fds report NVAL without waiting, and empty
  polls honor the timeout. Unsupported backends/event bits fail with ENOTSUP.
- Retains pipe objects while waiting. Windows pipe/poll support, broader poll
  flags, guest SIGPIPE handling and concurrent close/reuse remain unverified.

The patch does not use the emulator's incomplete kqueue read/write filters.
No SDK or sibling emulator checkout was modified. The SDK time.h has Linux's
CLOCK_MONOTONIC number, which selects a different native clock; native probe
elapsed time uses sceKernelGetProcessTime instead. Linux uses CLOCK_MONOTONIC.

## Evidence

`looper_backend_probe` checks pipe bytes, partial reads and level readiness,
nonblocking EAGAIN, fcntl flags, bounded timeout, a delayed writer on another
thread, HUP/EOF and closed-fd NVAL. Empty-fd poll must really wait. The same
artifact fails with the prepatch emulator and passes with the new one.

`looper_guest.c` is compiled against the actual Android NDK headers and import
libraries, then loaded through the Bionic loader. It checks all eight exports,
per-thread identity, prepare reuse, ALLOW_NON_CALLBACKS enforcement, acquired
references surviving thread exit, timed/infinite waits, cross-thread wake and
100000 coalesced wake requests. It also checks multiple ready descriptors,
removal of pending responses, data/ident delivery, callback self-replacement,
HUP and NVAL. Four complete worker-thread lifecycles must restore the independent
native fcntl-based count of open descriptors in the fixture's 0..255 range.

A host negative control disables the TLS reference release. The fixture then
fails with two leaked descriptors. The restored implementation passes the host
suite; current native execution/repeat reports and hashes are under `looper` in
../verification.json. The standalone fixture is required because Cordial MCP
cannot exercise this pre-client Orbis ABI.

The official client now reaches ANativeWindow_release during relocation.
Constructors, JNI_OnLoad, login and gameplay have not run. The next bridge must
provide a real native window object and connect its lifetime and dimensions to
the existing graphics/WSI implementation; a nonzero placeholder is insufficient.

## Next-window integration pointers

The client imports ANativeWindow_acquire/release/getWidth/getHeight/fromSurface.
`graphics/egl_bridge.c` currently validates one private `window_token` through
cordial_egl_native_window and eglCreateWindowSurface, with render-thread ownership
and explicit EGL attach/detach. That token is a synthetic fixture boundary, not
an Android window lifetime implementation. A future peer must connect to that
validated backend rather than return an arbitrary non-null pointer. The Rust
`android/window.rs` reference assumes a process-owned host window and ignores its
acquire/release calls; that assumption must be checked against the new native
window and actual JNI Surface lifecycle before reuse.


## 2026-10-31: remove per-poll heap churn

The opt-in native allocation profile (run-pmpbq39o, 240-second observation)
counted 399310066 malloc calls and 397162315 C++ new calls. These overlap.
Inlining-aware symbolization of the exact owned ELF identified the two leading
new sites as poll_once_impl's Registration vector copy (40-byte requests) and
pollfd vector reserve (16-byte requests), not the unused guest ownership heap.
They account for 1524645 samples, approximately 98% of sampled C++ new calls.
The run reached the horse game's 3D scene and completed normally.

Poll now snapshots up to 16 registrations and 17 pollfds into per-call stack
storage. Larger registration sets retain vectors. All entries passed to poll
are initialized; unused stack entries are never read. No cache is shared across
recursive polls. Registration snapshots still occur under the mutex, callbacks
still execute outside it, and generation checks/pending delivery remain intact.
No timeout or readiness result is changed and no sleep is inserted.

The NDK fixture now also exercises 20 ready registrations (vector fallback)
and a callback that removes itself, registers another fd and polls recursively.
Its expected callback count changed from one to two; the initial test run failed
that stale counter assertion, then the corrected fixture passed on host and
shadPS4 run-k7ij69np, four full lifecycles with no FD leaks. All 86 host tests
pass. No additional Rust build is needed for this native-only change.

Looper counters are now emitted every ten seconds in standalone observations,
including runs without the browser bridge. Early post-change evidence shows
one worker polling with timeout=0 millions of times, mostly returning TIMEOUT,
with zero errors. That polling frequency is still real CPU work; eliminating
its allocations must not be described as eliminating the spin or proving FPS.

Post-change run-cob2c8qi completed300s: exit0, cleanup true, observation complete,
669presentations,17121main-loop polls, no RBXCRASH or Vulkan validation errors.
It rendered the horse-game3D scene. malloc9956861/new7158798 calls, no filtered
or dropped samples, zero guest-heap owned insertions. Old run:399310066/397162315
calls over240s. Despite the longer post-change run, totals are much lower;
servers/loading phases differ, so this is allocation evidence, not an FPS ratio.
A10s99Hz CPU profile after the fix has2271samples,680native, led by memset176,
Guard92, vertexpack80, memcpy76; malloc/bin bookkeeping no longer dominates.
The remaining allocation sample includes shader compiler/IR validation and
native Vulkan allocation, plus guest_poll. Full frame-phase timing remains next.
