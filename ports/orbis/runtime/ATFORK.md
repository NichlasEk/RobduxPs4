# Atfork registrations and unavailable process cloning

The libc provider now exports `__register_atfork` and `fork`. Registration really
stores the prepare/parent/child callbacks and their DSO handle. It returns zero
on registration or Android ENOMEM directly on allocation/ID exhaustion; it does
not report pthread-style errors through guest errno. Native errno is preserved.
Allocation failure has not been fault-injected.

`fork` currently **always fails with -1 / Android ENOSYS** on both host and Orbis.
It runs prepare handlers in reverse order, then parent handlers in registration
order, with ENOSYS visible to parent handlers and restored as the final error.
No child callback runs, and no child PID or process is fabricated. A real native
cloning backend is still needed if a client path requires successful fork.
The SDK's `fork.lo` delegates to `rfork_thread` via `rfork`; this is not evidence
that it can clone the combined Cordial/Android runtime correctly. No native
process-cloning syscall is attempted by this adapter. Existing native process
identity wrappers do not establish process-cloning support.

Non-null-DSO `__cxa_finalize` removes that DSO's atfork registrations after its
C++ callbacks have finished, even if no C++ callbacks were registered. Null-DSO
finalization preserves atfork registrations, matching the vendored Bionic
`libc/stdlib/atexit.c` behavior. Later actual library unload removes them.
The same registry owns finalizers and atfork entries so native exit teardown
cannot destroy the atfork registry before guest C++ finalization.

A recursive native mutex serializes registration, dispatch and removal. Stable
IDs avoid iterator invalidation when a callback changes registrations. This
adapter defers registrations made during an attempt to the next attempt and
skips registrations removed before their turn. That is an explicit policy for
callback mutation, not a claim to match every Bionic revision's iteration details.
Callbacks must not wait for another thread to register/finalize while dispatch
holds this lock. Concurrent DSO unloading or reentrant fork is not verified.

## Evidence

The two Android NDK fixtures use the real CRT's hidden `pthread_atfork` wrapper,
which supplies each library's actual `__dso_handle`. Their imports include
`__register_atfork` and `fork`. The extended `finalizers_probe` checks:

- Reverse prepare and forward parent callback order, no child callback, exact
  -1/ENOSYS failure and independent native errno.
- Callback retention across a reference-counted close and removal on final
  close, followed by another failed fork after the code has been unmapped.
- Reload, null-DSO C++ finalization, and later close with correct cleanup.
- Null callbacks, direct registration from Android, reentrant registration during
  prepare, deferral to the next attempt, and selective removal by DSO.
- Existing finalizer tests, including multithreaded finalization and native exit.

A negative control makes DSO cleanup remove every registration. The host probe
then fails rather than passing after callbacks belonging to other libraries are
lost. Restoring the selective cleanup passes. Tests and reports are recorded
under `atfork` in `../verification.json`, separately from historical finalizer
reports. Emulator evidence does not establish physical PS4 behavior or successful
fork. Cordial MCP cannot exercise this pre-client Orbis ABI; the standalone NDK
fixture is required for these checks.

The private client now reaches `ALooper_acquire` during relocation. Constructors,
JNI_OnLoad, login and gameplay have not run. Android looper ownership, polling,
wakeup and descriptor readiness need a real implementation next.

## Looper follow-up evidence

The client's dynamic imports include acquire/prepare/removeFd/forThread/release/
addFd/pollOnce. None is implemented by the Orbis Android provider yet. The Rust
reference is `crates/cordial-runtime/src/android/looper.rs`; its Linux epoll
backend cannot simply be linked into Orbis. Its leaked per-thread allocation is
also not proof of correct Android reference lifetime for a new implementation.
The installed NDK `android/looper.h` defines the ABI and documented return values.

OpenOrbis declares sceKernelCreateEqueue, sceKernelWaitEqueue,
sceKernelAddUserEvent, sceKernelTriggerUserEvent and sceKernelAddReadEvent.
The pinned emulator e3ce810 `kernel/equeue.cpp` supports user events, but
`SupportedEqueueFilter` excludes read/write filters, and no AddReadEvent binding
is registered there. Its kevent loop currently logs unsupported filters and
continues; that must not be mistaken for a working readiness subscription.
Before accepting a looper backend, exercise real unread/read descriptor
transitions, bounded waits, wakeup from another thread, callback removal and
per-thread lifetime, with a negative control. Native API declarations alone are
not either emulator or physical-console evidence.

## Shell availability and abort

`system(NULL)` reports zero: this Android runtime has no shell backend. Non-null
commands, including an empty string, return -1 with Android ENOSYS and preserve
native errno. No command is executed and no atfork callback runs. The NDK
finalizer fixture checks the query, `exit 0`, an empty command and unchanged
callback counts. This remains a functional gap if the client requires a shell;
it is not a successful no-op command implementation.

The `abort` import emits the saved abort message, when present, then calls native abort. `__assert` and `__assert2` emit file/line,
expression and (for __assert2) function diagnostics before aborting. Three separate
NDK-loaded host subprocesses must reach the calls and terminate with SIGABRT;
the assertion diagnostics are checked. This does not establish equivalent
physical PS4 fatal-signal behaviour or a complete Android signal implementation.
