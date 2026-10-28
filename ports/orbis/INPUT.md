# Roblox UI input in shadPS4

From the Cordial checkout run:

```sh
ports/orbis/play-input.sh
```

Uses the existing local APK/client/settings and opens a separate shadPS4 profile
on the current X11/XWayland display. It observes for up to 60 seconds, then
performs teardown; startup plus observation has a 120-second deadline.
No credentials are supplied or saved by this launcher.

| Input | Action |
| --- | --- |
| Left stick, D-pad, WASD or arrows | Move the UI pointer |
| Cross, N or keypad 2 | Left mouse press/release |
| Circle, B or keypad 6 | Android Back key press/release |

Keyboard bindings are shadPS4 defaults in this isolated profile. The pointer
starts at (640,397), over Sign In on the initial 1280x720 welcome page. Roblox
renders its own pointer. This is a controller-to-mouse adapter for menus, not
native Roblox gamepad movement. Text entry is not connected yet. Back delivery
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

The known crash also occurs without a click. Longer interactive sessions are
not stable yet; the launcher is a diagnostic, not a playable release. Android
API 26 and GLES3 remain explicit diagnostic settings. Physical PS4, gameplay,
authentication and text input remain unverified.

The standalone Orbis runner is used because Linux Cordial MCP cannot attach to
these native PS4 probes. Synthetic input is explicitly named and kept separate
from native scePad observations. No client code or private captures are committed.
