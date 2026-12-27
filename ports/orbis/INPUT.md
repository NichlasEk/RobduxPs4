# Roblox UI input in shadPS4

From the Cordial checkout run:

```sh
ports/orbis/play-input.sh
```

Uses the existing local APK/client/settings and opens a separate shadPS4 profile
on the current X11/XWayland display. It observes for up to 300 seconds, then
performs teardown; startup plus observation has a 420-second deadline.
No credentials are supplied or saved by this launcher.

| Input | Action |
| --- | --- |
| Left stick, D-pad, WASD or arrows | Move the UI pointer |
| Right stick up/down, I/K | Scroll the list under the pointer from 1.12 |
| L1/R1, Q/U | Scroll one step up/down from 1.12, hold to repeat |
| Cross, N or keypad 2 | Left mouse press/release |
| Circle, B or keypad 6 | Android Back key press/release |

The 1.14 runtime PKG enables `client-direct-pad`. Home starts with pointer
controls. Each game starts with a PlayStation controller when the client
supports it. Roblox also reports `onGameLoaded` on Home, so the experience
start and stop notifications select the controls.

Inside Roblox, **Options** (Enter) switches between gamepad and mouse plus
keyboard. In the latter mode, the left stick sends WASD and the right
stick turns the camera. **R3** (M) temporarily restores the pointer and
scrolling. Press R3 again to return to the selected mapping. Leaving a game
restores Home's pointer controls. Options on the Robdux launcher still
starts the configured client.

The gamepad uses the six `NativeInputInterface` callbacks described in
[ADR-064](../../docs/adr/ADR-064-a-gamepad-axis-call-is-a-stick-not-an-axis.md). If any are missing,
the keyboard and mouse mapping takes over. The port sends each stick as one vector,
the D-pad as a hat and L2/R2 as analogue triggers. The touchpad click sends
Start. The game decides what each input does. Switching out of gamepad mode,
opening the keyboard or losing the controller releases buttons and centres
the axes before disconnecting.

Keyboard bindings are shadPS4 defaults in this isolated profile. The pointer
starts at (640,397), over Sign In on the initial 1280x720 welcome page. Roblox
renders its own pointer. Selecting a text field now opens the Orbis IME
dialog. Click its text area with the mouse, type, then select OK; Cancel keeps
the prior value. Start with dummy text. Actual keyboard entry and authentication
still need an interactive check. Back delivery
is covered by a JNI fixture; its effect in the real client is unverified.
Disconnect/read failure releases held buttons. Input is polled on the Activity
controlling thread, with per-call JNI local frames and checked exceptions.

## Evidence and limits

- `run-gvh6tix5`: an explicit synthetic cross press/release through the same
  pointer adapter opens the login form. Captures 7 and 15 were visually inspected;
  capture 15 includes the Roblox logo, background and mouse pointer. The run
  subsequently crashes at code `0x203d8890b`, read address `0x91` and **fails**.
- `run-gpxg2d82`: five-second synthetic click run completes observation and
  teardown. Three input deliveries (move, down, up), but only four presentations;
  captured frames predate the changed UI. This proves delivery/lifecycle only.
- `run-6qadylqo`: native scePad opens and the five-second no-click control passes.
- `run-di99i71p`: visible native-pad test reports read=0, connected=1. No button
  transition was observed before the same 0x91 crash. This is not proof of a
  physical controller button activating Roblox.
- `run-cxno6da8`: final eight-second retry exhausts flexible graphics memory
  in glTexStorage2D before the scripted click. No additional input success is
  inferred from this failed run.
- 76 host tests pass, including JNI argument/class checks, exception short
  circuiting, deadzone, clamping, held-button edges and disconnect release.

The failures above describe the previous build. The corrected graphics and heap
paths now complete run-d67hh62m (300 seconds, 587 presentations) and run-n6cf80g6
(30 seconds, 142 presentations). The user confirms pointer movement without a
crash in the five-minute run. This remains a diagnostic, not a playable release. Android
API 26 and GLES3 remain explicit diagnostic settings. Physical PS4, gameplay,
authentication and text input remain unverified.

The standalone Orbis runner is used because Linux Cordial MCP cannot attach to
these native PS4 probes. Synthetic input is explicitly named and kept separate
from native scePad observations. No client code or private captures are committed.

Text entry work: the client asks for `gameActivity_showKeyboard` with the field
handle and initial text. NativeTextBoxInfo must be registered before JNI_OnLoad.
The platform dialog edits UTF-16; only accepting it dispatches syncTextbox and
nativePassText. Cancelling preserves the engine contents; pad navigation is
suppressed while editing. The dialog text is never written to port logs.
The emulator password patch also masks PASSWORD dialogs and removes plaintext
and character-code logging. Full interactive text verification is pending.

Dialog opening is observed twice: run-phzs0i4w and run-wlbly09x. The latter
requires an actual dialog-open event or fails. Earlier runs 2fts3zr4 and 5snuv4ow
completed their general lifecycle but FAILED the text objective: the first
cached a missing class, and the second addressed the wrong receiver class. The
observed receiver is com/roblox/client/startup/NativeHelper. All 78 host tests
pass, including UTF-16 supplementary characters, stale handles, cancellation
state, password types and the exact constructor/callback descriptors.

## Done/text completion correction

The user successfully typed into the host dialog in run-z14arjnf. Done reached
our callbacks but String.getBytes was unresolved, so `TEXT committed` was not
evidence of acceptance. That wording is corrected. The framework now provides
UTF-8 conversion, and password dialogs use BasicLatin to avoid INVALID_PARAM.

Runs run-averx1uc and run-xxshblwo pass `--client-text-roundtrip-test` together
with `--client-input-click-test --client-text-dialog-test`. This diagnostic
dismisses the host dialog, submits a fixed dummy value through finish_text,
changes focus to password and back, and requires Roblox to return the exact
value. This is a synthetic callback test, not automated host typing. The first
run's frame 31 visibly shows the dummy username after focus changes. Try Done
and then select the other field; visible text in a still-focused field has not
been verified. No authentication attempt is made by the test.

For the experimental Firefox verifier, use `ports/orbis/play-web.sh`. See
[Firefox setup and limits](firefox/README.md). The verifier opens and sends
messages, but the real challenge currently stalls and times out; authentication
is not verified. This adapter is separate from the future PS4 system browser.

## Keyboard closing immediately

The modal editor now retains the opening mouse press until editing ends. The
previous forced release while the dialog was open could make Roblox blur a
click near the field's upper padding, aborting the keyboard immediately. The
adapter also waits for neutral buttons after closing so a held click is not
replayed into the form. Engine focus-loss requests are still honored.

The synthetic text-dialog test now targets (670,312) and requires sustained
modal activity. Runs run-0vvr4z7w and run-6645xj2p pass; run-ph6cz5e1 preserves
the text round trip. Human keyboard retest remains pending.
