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
