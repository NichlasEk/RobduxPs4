# Activity teardown and the futex clock epoch

The Android probe previously returned from main without GameActivity teardown.
It now explicitly calls the registered natives in the existing Linux runtime's
order: focus false, pause, surface destroyed, stop, terminateNativeCode. This
reuses the lifecycle contract in native/game_activity.cpp and
crates/cordial-runtime/src/android/looper.rs, not guessed ELF exports.

All signatures and callbacks are preflighted before side effects. A partially
executed chain cannot be replayed. JNI exceptions and native exceptions fail;
finish_requested allows teardown. The handle is cleared only after termination
returns. The destructor does not implicitly call engine code. A 500 ms looper
grace follows successful teardown, matching the existing Linux path.

The expanded Activity fixture checks actual calls/handle/object/order, missing
and wrong signatures, pending exceptions, finish requests, repeated stop/start,
and injected failure at each of five callbacks. It passes on host and shadPS4.

## The next real failure

In run-t8oz8pd1 all five real-client callbacks returned, but native exit still
failed. Explicit phase and finalizer tracing in run-eu_80h1d located the wait
inside the first guest finalizer. Parent-launched GDB samples found the main
thread in the adapter's timed futex wait. Earlier short GDB samples still caught
the looper grace: they did not establish a destructor deadlock.

The SDK's std::chrono::steady_clock::now calls native clock_gettime(1). This was
checked in our own linked probe, not by disassembling Roblox. Orbis clock 1 is
CLOCK_VIRTUAL (CPU time); Android CLOCK_MONOTONIC correctly maps to native 4 in
clocks.cpp. The futex adapter compared Android absolute deadlines with that
incompatible C++ clock epoch. Even relative waits and the observation/grace
windows used CPU time instead of elapsed monotonic time.

monotonic_clock.h now uses native clock 4 on Orbis and CLOCK_MONOTONIC on host.
Futex relative and monotonic absolute deadlines, probe observation/grace and
futex fixture elapsed measurements use it. Realtime absolute waits retain their
realtime clock. The SDK and emulator were not modified. This is a targeted fix;
other SDK chrono callers have not been globally audited or replaced.

The independent test obtains deadlines from the Android clock provider, then
waits on a matching futex word. A separate 200 ms rescue wake bounds the old
implementation. The old implementation fails in run-b1cuj2bt; the fixed one
expires the 20 ms deadline with ETIMEDOUT before the rescue, for both monotonic
and realtime. Elapsed time is independently sampled through the Android clock
provider and must fall between 10 and 150 ms. Existing wake counts, masks,
relative timeouts and errno checks remain.

## Real-client result

In run-qo4slt7m, all five lifecycle callbacks and all seven registered guest
finalizers return, and shadPS4 reports guest "Exiting with status code 0".
client_probe passes its startup/observation/teardown contract. Final runs and
hashes are recorded under verification.json activity_teardown_and_clock.

The runner now additionally requires teardown and guest-finalizer completion
for an Activity PASS. It still distinguishes rendered_frame_verified=false,
zero presentations, and the real GLES3 capability rejection. The emulator UI
retains its exit dialog, so the runner cleans up its process group *after*
observing guest exit; this is not a natural host-emulator exit or a physical
PS4 result. No _exit shortcut, skipped finalizer, version spoof or client patch
is used to turn a hang into success.

The optional finalizer trace records entry/return IDs and addresses, preserving
normal finalization. Its stream must survive process exit; other users default
to no tracing. No raw private-client logs or binaries are committed.

Cordial's Linux MCP cannot attach to standalone Orbis probes. The existing
isolated runner supplies lifecycle/exit evidence; GDB was launched as parent
because host ptrace policy does not allow sibling attachment. Sober's documented
local corpus file was absent. docs/traces was searched; no client disassembly
was needed. Graphics remains the next independent blocker; see
../graphics/GLES3_GATE.md.

## Additional repeat limitation

run-rltb92d2 encountered binary-looking bytes in the probe log during AppBridge
startup, before teardown, causing the old runner to raise UnicodeDecodeError.
Its finally block cleaned up the emulator but the result report was incomplete.
The cause of those bytes is not established. The runner now decodes diagnostics
without crashing and marks malformed UTF-8 as invalid evidence, never PASS. A
regression checks malformed text containing a PASS marker is still rejected.
Subsequent clean-log repeats completed lifecycle/finalizers/exit. This transient
requires separate log/stdio investigation; it is not claimed fixed by the clock
change and the interrupted run is not counted as a successful shutdown.
