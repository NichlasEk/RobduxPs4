# Android C++ finalizers

The Orbis libc table exports `__cxa_atexit` and `__cxa_finalize` through
`finalizers.cpp`. Guest callbacks live in a separate native-mutex-protected
registry; they are not registered individually with the native C++ ABI.
Finalization consumes the last matching entry before calling it outside the
lock. A null DSO consumes all entries. Repeated calls do not repeat callbacks;
callbacks may register new work, recursively finalize, or join another thread
which finalizes. Concurrent finalizers consume each entry once, but callbacks
may overlap; this is not a guarantee of serialized callback completion.

Successful registration preserves guest errno. Allocation or native exit-hook
registration failure reports Android ENOMEM; these failure paths have not been
fault-injected. The wrappers preserve native errno, including around guest
callbacks, without overwriting errno changes intentionally made by a callback.
A null callback is accepted and skipped, as in Bionic.

The first registration installs one native `atexit` hook. The registry is
constructed before that hook is installed, so its own C++ destruction occurs
after guest finalization. This covers the normal native process-exit path tested
below; registrations from later native teardown after that hook has run are not
a supported lifecycle. Guest thread-local destructors,
concurrent unload while a callback is executing, quick exit and abnormal process
termination are outside this verified scope. There is no new guest `exit`
provider here. Bionic also flushes guest stdio during null-DSO finalization;
this callback provider does not yet integrate that separate cleanup operation.

## Evidence

`finalizers_guest.cpp` is built twice with Android NDK r30 API 26's actual
`crtbegin_so.o` / `crtend_so.o`. Compiler-generated static objects register their
destructors and the CRT calls `__cxa_finalize(__dso_handle)` through DT_FINI_ARRAY
on real loader `dlclose`. Unused CRT sections are garbage-collected; the fixture
does not import `__register_atfork` or supply a fake implementation of it.

The host CTest `android_cpp_finalizers` and Orbis `finalizers_probe` exercise:

- Two libraries with distinct DSO handles, reverse registration order, repeated
  finalization, reference-counted close, unload and reload.
- Null-DSO global finalization followed by close without duplicate destructors.
- Callback registration and recursive finalization, and a callback joining a
  separate finalizing thread, detecting a lock held across the callback.
- Two registering/finalizing threads with 64 independently counted callbacks.
- Native/guest errno separation.
- Returning from main with a guest library still loaded. The final PASS is
  printed by an exit checkpoint only after the guest destructors actually run.
  The emulator runner also requires explicit guest exit zero before cleanup.

A host negative control deliberately removes the DSO filter and fails the manual
fixture (`FAIL manual finalizers 38`). Restoring the implementation passes the
full host suite. Current execution reports and exact hashes are recorded in
`../verification.json`; emulator results are not physical-PS4 evidence.

At this increment the official private client stopped at `__register_atfork` during relocation,
before constructors. Do not turn that import into a success stub: its callback
registration/unregistration and the port's process model need an explicit policy.
The standalone fixtures are necessary because Cordial MCP cannot observe or
exercise this pre-client Orbis loader/ABI stage.

## Atfork follow-up

The vendored Bionic reference
`third_party/mcpelauncher-linker/bionic/libc/bionic/pthread_atfork.cpp` stores
prepare/parent/child pointers with a DSO handle. Registration returns an error
number directly (ENOMEM), rather than -1 plus errno. Prepare handlers run in
reverse order, parent and child handlers in registration order. Its
`stdlib/atexit.c` removes matching registrations after non-null-DSO finalization.
These are observable semantics to preserve when implementing the next import.
The subsequent [atfork adapter](ATFORK.md) implements registration, DSO removal
and a failed-fork path, but no successful process cloning. Before adding that,
verify the native process model and build a separate fixture for registration,
ordering, error returns, unload cleanup and the supported fork behavior. Do not
mistake successfully storing callbacks for proof that PS4 can fork this process.

## Immediate and normal process exit

The provider exports `_exit` directly from native libkernel (verified undefined
native import in finalizers_probe.elf), and `exit` from native libc. Normal exit
uses the existing native atexit hook to drain guest finalizers. Immediate exit
must terminate every thread without running either guest or native callbacks.
The SDK is unchanged. Its `_Exit` implementation likewise calls native `_exit`.

The NDK fixture loads real C++ constructors/destructors, starts a blocked worker,
and invokes the imported function. An external subprocess checks codes 0, 37,
255, 293 and -1, including low-byte conversion. The normal-exit control replaces
the guest `_exit` binding with the production `exit` provider and observes both
native and guest callbacks; the immediate-exit checks must reject this run.
Twenty host repetitions cover all five statuses and the control each time.
Native emulator runs cover the same statuses, plus normal finalizer and mutex
regressions and the official client. Buffered stream flushing and calling from
a worker are not covered; no physical PS4 execution is claimed.

shadPS4 e3ce810 previously implemented the kernel exit import as an unreachable
fatal-dialog path. The cumulative local GPL patch now prints the requested code
to stderr and uses host `_Exit`, stopping the entire emulator without host C++
finalizers. Other guest exit paths also benefit. For `--immediate-exit`, the
runner requires the actual subprocess status before cleanup, the guest BEGIN
marker and no FAIL lines. A marker alone is insufficient. Xvfb descendants can
still require isolated group cleanup after the wrapper has already terminated.
The negative control is deliberately a failed report, retained in the ledger.


## ISO C _Exit alias and buffered-output check

The Android provider now exports _Exit at exactly the same address as _exit.
The probe checks pointer identity before loading the NDK fixture. The fixture
imports both names, using _Exit for the requested termination and _exit for
setup failure. This preserves the existing native process-wide exit path.

The immediate-exit tests now keep a marker in an explicit 4096-byte stdio buffer
on a separate file. External host and emulator observers require an empty file
after termination. The normal-exit control binds _Exit to exit and must both run
registered guest/native finalizers and flush the marker. Thus buffered flushing,
previously untested above, is now covered for this native stdio stream. It does
not add a claim about every Android buffered stream or invoking exit from a
worker. Five statuses (0, 37, 255, 293, -1) cover process exit conversion while
a live worker is blocked. Physical PS4 remains unverified.

MCP cannot attach before relocation, so the independent NDK fixture plus an
external process/file observer verifies the termination boundary. The actual
client diagnostic and exact reports are in verification.json.
