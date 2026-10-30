# Bounded gameplay-key diagnostics

The standalone Orbis probe has no Cordial MCP socket. The existing private
control-client.py harness now accepts --key w/a/s/d/space/escape and --hold-ms
50..2000 (default500). It uses the exported NativeGLInterface.nativePassKeyEvent
platform callback; it does not inject compositor input or engine code.

Codes match Linux Cordial's verified evdev path in
crates/cordial-runtime/src/android/input.rs: W17, A30, S31, D32, Space57, Escape1.
Android AKEYCODE_W51 would be a comma in this native interface. The pointer's
back action now uses Escape1 as well, instead of Android Back4.

The guest main loop owns the release deadline. It releases the held key even if
the controlling Python process exits, and releases it at normal observation
teardown. A release-result file acknowledges callback delivery. It is not proof
of player movement. Only one diagnostic key may be held, and key requests while
the text editor owns focus are rejected. No password text is read or logged.

```sh
python3 ports/orbis/control-client.py RUN --key w --hold-ms 2000 --timeout 5
python3 ports/orbis/control-client.py RUN --capture --timeout 5
```

Host activity_boundary and android_scanned_input tests pass. The callback fixture
checks the exact JNI class, down/up flags, evdev code, zero modifiers/repeat,
invalid arguments and exception propagation. Real movement needs a fresh frame
comparison, recorded separately below. This diagnostic path does not turn the
existing stick-to-pointer pad mapping into a complete gamepad implementation.

The opt-in observation window can now run up to600seconds, with a host timeout
up to720seconds; both bounds remain finite and defaults remain5/30seconds.
This allows a single longer loading/stability observation without overlapping
clients. Unavailable GPU device creation during concurrent probes is documented
in graphics/ETC2.md; run emulator tests sequentially.

## Real observations, 2026-10-30

run-4iw9aaja completes300s with normal exit0. Escape opens/closes the game menu;
build/gameplay-key-escape.png is fresh evidence. The later W request was sent
after completion and timed out; it is not movement evidence. The controller
now rejects a results.json marked completed before writing any command.

run-9mja9uye uses600s. Escape again opens/closes the menu. After loading, fresh
build/movement-before.png shows the textured avatar, terrain and zoo entrance.
W and D held2000ms are acknowledged with paired releases, but
movement-after-w.png and movement-after-d.png show no clear displacement against
the fixed entrance geometry. A ground click followed by W makes the avatar
absent in movement-after-focus-w.png, while the camera remains fixed; that is
ambiguous, not proof of movement. Space is delivered too. UI animations continue.
The next investigation must distinguish game/tutorial movement locking, input
handling and slow simulation/rendering; the callback ABI and evdev mapping match
native/game_activity.cpp and crates/cordial-runtime/src/android/input.rs.
Do not call this complete playable controls or jump support.

Final run-9mja9uye result:600s observation complete, normal exit0, cleanup
complete,533 presentations and22 input events. All six key presses have matching
releases. Gameplay remains unverified in the runner result.

## Held-key keepalive control

`--key-keepalive` opts into Linux Cordial's `idle_keepalive` behaviour for the
bounded key hold. Each main-loop tick resends the last real diagnostic pointer
position with zero delta and no buttons. It does nothing before a pointer event;
it stops at release. The default remains off, so both paths can be compared in
one run. The private command now has three integers: code, hold_ms, keepalive
(0 or1). Use the matching controller and rebuilt probe together.

run-hza0_s7s compares W/2000ms off/on twice, first during loading and then with
the avatar visible. Releases report0 versus116/117 pointer refreshes. Fresh
build/key-keepalive-before.png, key-keepalive-off-w.png and key-keepalive-on-w.png
show no clear displacement relative to the entrance. No clear presentation-rate
improvement was observed in these short windows. This is a diagnostic control,
not a movement fix or evidence that longer holds cannot help.

The run then exits133 with RBXCRASH OutOfMemoryGraphics at glTexStorage2D.
Last observation is392 presentations/23989 polls; cleanup completes, no VUID.
The failure preceded acknowledgement of the subsequent wheel request; do not
attribute the crash to that wheel command. Storage errors now distinguish
budget/revision exhaustion from backing allocator failure and report requested,
resident and direct bytes. No budget or allocation semantics changed.

Diagnostic repeat run-eu4gs853 completes600s normally (exit0, cleanup complete,
605 presentations/18 input events, no VUID or storage rejection). The Settings
sequence succeeds. The OOM is therefore intermittent/unreproduced with the new
reporting, not fixed or proven to be a budget cap. UI navigation is Off in the
visible control settings. The built-in performance overlay reports CPU1328.14ms
in build/storage-controls.png; memory/GPU readings are0 and are not reliable
resource measurements on this incomplete platform. It is a single CPU sample,
not a frame-rate benchmark. Next: profile the native graphics/frame work and
retain the new rejection report if the allocation failure recurs.

Validation: native integer_vertex_probe run-vr29l5om passes with Vulkan
validation and complete cleanup. All86 host tests pass. Release build passes;
parallel cargo test --workspace hits the existing updater environment-sensitive
test, which passes alone. The full serial suite passes1885 tests,38 ignored.
Standalone Orbis has no Cordial MCP endpoint; these controls use its existing
private platform harness, not engine injection or compositor input.
