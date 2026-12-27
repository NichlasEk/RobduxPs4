# PS4 game controls and bounded gameplay-key diagnostics

## Physical pad and game startup in runtime 1.14

The runtime package uses `client-direct-pad`. Each experience starts in
PlayStation gamepad mode if all six controller callbacks are available.
See [PS4 input](../INPUT.md) for the controls. `INPUT native gamepad available=1`
means the client exports all six functions. `INPUT native connected=1`
records a connection and `INPUT native axis=0 active=1` records a left-stick
deflection. Check for the corresponding zero on release. To compare the
two mappings, try walking towards a fixed landmark before and after Options.

In keyboard mode the adapter offers the last real pointer position every
250 ms during a join, with zero delta and no button transitions. The initial
window runs for up to 30 seconds. On the load notification it restarts
and covers eight seconds after the first subsequent presentation, capped
at 30 seconds from the notification. The pad must be connected and idle.
Text editing, cursor mode, gamepad mode and Home suppress these hovers.
The standalone control harness below keeps its own opt-in 120-second schedule.

For a comparison, create an empty `/data/cordial-no-game-seed` before
joining. Remove it before the next join to restore the usual schedule.
Look for `INPUT game seed hover=` in the client log. The historical tests
below show why a callback count alone cannot establish that an avatar moved.

## Standalone control harness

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


## Startup pointer state, 2026-10-30

Linux Cordial already handles the same dead-WASD/live-Escape symptom in
`input.rs::NewGameSeed`; see `docs/analysis/movement-keys.md`. Its schedule had
not been connected to the Orbis probe. Held-key keepalive is different: it
starts after joining, when the game's initial input choice may already be made.

The standalone Orbis control harness has an opt-in diagnostic watching its existing
experience-start and game-loaded notifications. When enabled it offers the last known pointer position with zero delta and
no buttons every250ms, without consulting or modifying engine state. No known
pointer means no delivery. Text editing suppresses delivery. Native loading
outlasted the upstream eight-second period, so the diagnostic window is bounded
to120seconds after the latest notification. Neither window fixed first-spawn
movement in the tested Zoo Tycoon joins; the diagnostic is OFF by default. Late ticks send at most one hover,
not a backlog; the scheduler uses the existing Orbis monotonic clock.

`control-client.py RUN --game-seed off` disables this path for a control join;
`--game-seed on` re-enables it. Change the policy before joining. It does not
restart an expired window. `--move X Y` now exposes the already existing pure
pointer command without synthesising clicks. Standalone Orbis has no Cordial
MCP endpoint, so these use its existing private platform command boundary.

`run-o_q8d6l0`: the initial8s schedule sent46 hovers, but W2000ms did not move
the character. After the UI's Respawn action and a bounded90s hover stream,
W2000ms moved towards the entrance and S2000ms moved back and turned the
character. Fresh `seed-respawn-before.png`, `seed-respawn-after.png` and
`seed-respawn-after-s.png` under ignored build/ show that against fixed geometry.
Respawn and the longer stream are confounded here; this alone does not prove a
startup fix. Run completes600s, exit0, cleanup complete, no VUID/crash/storage
rejection.

Schedule tests exercise timing, duplicates, expiration, late ticks, notification
restart and both8s/120s windows. Host86/86 pass; native activity_probe
run-8yqv7sha passes with complete cleanup.


`run-8viw4wei`: the120s window delivered586 hovers across home/start/load.
The idle and W2000ms captures (`seed-long-before.png`, `seed-long-idle.png`,
`seed-long-after-w.png`, `seed-long-delayed-w.png`) show no movement, including
a delayed check. The policy was switched off before respawning. The run's600s
limit expired after the respawn capture, before another key was sent, so it is
not evidence for respawn alone. Exit0, cleanup complete, no VUID/crash/storage
rejection. The automatic schedule is consequently off by default: porting a
known Linux workaround did not demonstrate a native fix.


`run-tz3994qk` uses the final default-off build: no seed hovers, and W2000ms
again leaves the initial character stationary (`respawn-control-before.png`,
`respawn-control-initial-w.png`). Escape -> Respawn -> confirm is then driven
through the ordinary UI. Before a post-respawn key test, the client exits133
with OutOfMemoryGraphics at glDrawElements; cleanup completes, no VUID.
Thus respawn alone is still NOT verified as a workaround.

The adapter explains this crash exactly:

```
PS4GL allocation rejected: texture/uniform frame budget
snapshots=1483 payload=259083632 reserved=171180032 pages=148
textures=262699664 targets=44564800
```

This is the256MiB PS4GL_UPLOAD_BUDGET in upload_uniforms, not the512MiB CPU
texture-storage limit fixed previously. No storage rejection preceded it.
The next memory investigation should examine a safe submission/continuation
boundary before a draw exhausts frame upload storage, preserving target colour,
depth/stencil, query state and current draw bindings. Do not flush halfway
through vertex/uniform upload, discard queued work, or merely raise limits.

Current result: movement is possible with the existing key ABI, demonstrated
by the W/S screenshots after respawn plus hover stream in run-o_q8d6l0.
Neither startup schedule fixes first spawn, and respawn alone remains unproved.
No claim of reliable playable controls, complete graphics or physical PS4 support.


## Actual pointer deltas, 2026-10-31

The private absolute pointer command always supplied dx=dy=0, even for a changed
position. It now matches input.rs::mouse_delta: first unknown position has zero
delta; later commands subtract the previous known position; button press/release
at the same coordinates remain zero. Game-seed and key-keepalive hovers still
have zero deltas. Logs report the delivered delta (no account material).

Native optimized client builds; existing activity_boundary and
android_scanned_input host tests pass. In run-1mtr5r6l a bounded120s stream
sent400 alternating8pixel moves from Play through start/load and into the world.
The log confirms +/-8 deltas and startup/load notifications. W2000ms afterwards
did not visibly move the view; the local avatar was absent in both fresh images
(build/delta-world.png, build/delta-first-w.png). Other players/UI animated.
This corrects pointer semantics, NOT first-spawn movement. Do not enable an
automatic fake-motion stream as a fix. Existing game-seed remains OFF.

Leave returned to Home. A proposed second join was cut off by the600s observation
deadline; the controller's acknowledgement timeout is not evidence of a crash
or failed rejoin. Run exited0 with cleanup complete. Standalone Orbis has no MCP
endpoint; this used existing control-client.py boundary calls only.


`run-mz_wa6xq` is a separate early-key control with the same build. From Play,
105 W press/release pairs (500ms down, approximately500ms idle) were delivered
over110s, spanning experience-start and game-loaded notifications. The avatar
was visible. After this stream ended, a separate W2000ms hold again produced
no visible displacement (build/early-before-w.png, build/early-after-w.png).
Escape opened the menu. The proposed respawn positive control was NOT completed:
the360s observation deadline interrupted its pointer sequence. Exit0, cleanup
complete,869 presentations; no RBXCRASH or allocation rejection. The earlier
run-76xase85 remains the positive respawn evidence, not this run.

The pointer-only run ended with1330 presentations. These are bounded diagnostic
runs, not a movement fix or stability/FPS claims. Next discriminate another
experience and normal Linux Cordial with this APK, before attributing the
remaining first-spawn failure to a particular platform lifecycle callback.
Neither early-key nor moving-pointer streams are enabled automatically.

## First-spawn movement after performance work (2026-10-31)

The user reauthorized controls together with graphics/performance investigation.
Native run-29ls1ysx uses --client-control without --client-pad, the unchanged
JNI key bridge and the optimized native build. Saved authentication worked.
After dismissing Welcome Back and the leaderboard in Steal a Wild Horse:

- W/2000ms visibly moves the avatar toward the fence/chests; S/2000ms moves
  back and turns it around. Fixed fence/chest geometry changes consistently.
- D/2000ms moves sideways into the shop proximity region and the Shop opens.
  An A request while the modal was open is not used as movement evidence.
  After explicitly closing Shop, A/2000ms moves left; the final avatar is
  beside the small sign and the chest group is to its right.
- Escape/100ms opens the Roblox pause menu.
- Space/2000ms and its release are acknowledged, but the captured frame does
  not establish a jump. Jump remains unverified.

All presses have acknowledged automatic releases. No respawn was needed.
Private captures: build/upload-before-w.png, upload-after-w.png,
upload-after-s.png, upload-after-d.png, upload-after-a.png, upload-space.png,
upload-escape.png. The run completes600seconds with exit0 and cleanup/finalizers
complete. This is one positive first-spawn control sequence, not proof that
the older intermittent initial-movement issue is fixed or attributable to a
specific performance change. No input implementation changed in this increment.
The diagnostic key route is not physical gamepad support; smooth gameplay,
jump, camera controls and physical PS4 acceptance remain separate gates.

## 2026-10-31: horse-scene verification after WQM fix

run-u4ndpib4 reaches Steal a Wild Horse with the unchanged shadPS4 baseline
and native WQM fix85dbdbc. The same chest area now shows DESIGN YOUR RANCH,
Ranch/Golden/Halloween Crate labels, the Lost City of Gold poster and the
Halloween Pack sign without the old stripes. Capture:
build/horse-fixed-before-w.png. This is a real native client image, not an
offline replacement shader. Server/player/event contents vary between runs.

W2000ms advances toward the fence; S2000ms retreats; A1000ms moves left.
Space2000ms was captured during flight and after landing: world geometry moves
down with the rising camera and returns afterward. Captures are
build/horse-fixed-after-w.png, horse-fixed-after-sa.png,
horse-fixed-jump-{0,1,2}.png and horse-fixed-jump-landed.png. No respawn was
needed. This verifies this startup sequence, not every intermittent input
issue or physical gamepad/camera support.

A60second capture-free controller interval delivered600 pointer events (10Hz).
Two complete windows excluding the first partial interval and any nonzero
readback_calls contain60 presentations in26.105852s:2.298 presentations/s with
active input. Each30-frame window takes12.76–13.34s; descriptor allocation plus
retirement takes2.45–2.47s, about19percent. This is slow despite active input,
not a startup-total or idle FPS inference. An additional internal readback
window was excluded. Numeric rows: build/horse-input-timing.json.

The600second run exits0 with guest PASS, observation/finalizers/cleanup complete
and no validation/crash markers. No physical PS4 test or new performance fix
is claimed by this baseline. Next compare bounded descriptor reuse capacity
under the same scene and input schedule.
