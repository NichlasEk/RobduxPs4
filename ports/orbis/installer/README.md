# Robdux PS4 — Open-Source Release & Installer (Linux & Windows)

**Robdux PS4** runs the official Android x86-64 Roblox client natively on a
jailbroken PlayStation 4 (GPL-3.0-or-later, built on Cordial `v0.37.0`).

No Roblox code, APK, or assets are distributed in this repository or in the
public runtime PKG. Users supply their own official signed Roblox Android
x86-64 `.apk`.

## Upgrade to 1.17

[Download the 1.17 runtime PKG and checksum](https://github.com/NichlasEk/RobduxPs4/releases/tag/ps4-v1.17.0).
If your external client already works on 1.10 or later, install only
`Robdux-PS4-Runtime-1.17.pkg` over the existing title. Keep your client and
v6 ABI bridge. Versions from 1.15 show [update notices](#robdux-update-notices).
Download and install the PKG manually.

Games start in **gamepad mode**. Use both sticks and the game's own button
bindings. **R3** switches between playing and the pointer. **Options**
switches to the older keyboard and mouse controls for games that need them.
Press Options again to return to gamepad mode.

On **Roblox Home**, put the pointer over the list and move the **right stick**
up or down. Tap **L1** for one step up or **R1** for one step down. Hold
either button to repeat. No overlay is needed. The Robdux launcher still
uses L1 for cache management and R1 for music.

## Robdux update notices

The launcher shows the installed runtime version next to **ROBDUX**.
When a newer stable PS4 package is available, **New Robdux version**
appears in the menu and during early loading. Scan the QR code or open
[Robdux releases](https://github.com/NichlasEk/RobduxPs4/releases)
and install the new PKG manually. You can press Cross immediately.

At launch, Robdux checks GitHub in the background. It reuses a successful
result for six hours. The request uses no Roblox login, console ID or
installed version. Network errors leave the menu usable. To turn off
both the check and the banner, create an empty file named
`/data/robdux-no-update-check` on the console and restart Robdux.
Remove that file to turn checks back on.

## First installation

For a fresh installation use the [current installer](robdux_ps4_installer.py)
with the v6 bridge from the [1.10 release](https://github.com/NichlasEk/RobduxPs4/releases/tag/v1.10.0).
The current installer checks `native-flag-names.txt` beside the script or in
the source tree, then downloads a pinned copy if needed. For offline use,
put the 4,506-byte file from the 1.10 release next to the script. The old
installer needs this file beside it even when online.

Run step 1 before launching a fresh installation. Wait for **DONE! Activated**.
The installer reads the client files back over FTP and checks their SHA-256
hashes. Reinstalling the same version uses a second directory to keep the
active copy available until the new one is verified. Allow space for both.

## Screenshots (Physical PS4 FW `13.52`, Roblox `2.749.0.1427`)

| Boot / Shader Cache | Roblox Home on PS4 | Live 3D Gameplay on PS4 |
|---|---|---|
| ![Boot & Shader Cache](../screenshots/ps4-boot-shaders.jpg) | ![Roblox Home on PS4](../screenshots/ps4-roblox-home.jpg) | ![Live 3D Gameplay on PS4](../screenshots/ps4-ingame-3d.jpg) |

## Runtime and setup files

1. **`Robdux-PS4-Runtime-1.17.pkg`** — Clean open-source PS4 runtime PKG
   (`RBDX00002`, ~49 MB). Loads the user's provisioned Roblox client from
   `/data/robdux/clients/`.
2. **`ps4debug-ng-1.3.5-robdux-bridge-v6.bin`** — Open-source kernel ABI bridge
   (`ps4debug-NG v1.3.5` + Robdux v6 `/proc/self/maps` translator) that resolves
   the ~60-second `reason=304` disconnect by answering Roblox's inlined raw
   Linux `/proc/self/maps` syscalls from the real Orbis kernel `vm_map`.
   - **Verified in Robdux** — Live gameplay with v6 continued past 60 seconds
     on physical consoles running **9.60** and **13.52**.
   - **Other firmware** — The [ps4debug-NG 1.3.5 compatibility list](https://github.com/Pharaoh2k/ps4debug-NG/blob/1.3.5/README.md#supported-firmwares)
     includes **14.00**, **14.02**, **14.04** and **14.05**. Robdux gameplay
     on these versions remains unverified. A user on **14.00** reported
     no response in [issue #1](https://github.com/NichlasEk/RobduxPs4/issues/1).
3. **`robdux_ps4_installer.py`** — Pure Python 3 (zero third-party packages)
   GUI + CLI provisioner for Linux and Windows (bilingual SV / EN).

## Quick Start (Linux & Windows)

### 1. Prepare PS4
- Run **GoldHEN** (required for `kexec` / BinLoader).
- Enable **FTP Server** (port `2121`) and **BinLoader Server** (port `9090`).
- Do **not** load stock `ps4debug` first (the `v6` bridge includes `ps4debug-NG v1.3.5`).

### 2. Run the Installer

Open a terminal in the folder containing the downloaded files.

**GUI mode (Linux & Windows)**
```sh
python3 robdux_ps4_installer.py
```

**CLI mode**
```sh
python3 robdux_ps4_installer.py \
  --host 192.168.1.100 \
  --apk /path/to/roblox-x86_64.apk \
  --runtime-pkg Robdux-PS4-Runtime-1.17.pkg \
  --bridge-payload ps4debug-ng-1.3.5-robdux-bridge-v6.bin
```

### 3. Install & Play
1. Install `/data/pkg/000Robdux-PS4-Runtime-1.17.pkg` in GoldHEN Package Installer.
2. After each PS4 reboot, load `ps4debug-ng-1.3.5-robdux-bridge-v6.bin` once before launching Robdux — via any of:
   - The installer's **3. Load ABI Bridge (v6)** button (auto-detected if placed in the same folder),
   - Any standard PS4 payload sender (NetCat GUI, PS4 Payload Sender, or `nc <PS4-IP> 9090 < ps4debug-ng-1.3.5-robdux-bridge-v6.bin`), or
   - **Payload Guest** directly on the PS4 (place the `.bin` in `/data/payloads/` — no PC needed after setup!).
3. Launch **Robdux PS4** and play!

### DualShock 4 controls

In the **1.17 launcher**, press **D-pad left or right** before Play to
choose an in-game performance mode. **Standard** is selected on every launch.
**Fast** lets the client start the next frame sooner. **Fast+** also queues
one extra frame and may make controls feel slower. Start with **Fast** if a
game runs slowly. Relaunch with **Standard** if you see rendering problems.
The selection applies to games for this launch. Roblox Home keeps its usual
frame timing and controls.

| Where | Controls |
|---|---|
| Home and menus | Left stick or D-pad moves the pointer. Cross clicks and Circle goes back. Right stick and L1/R1 scroll. |
| In a game | Left stick moves, right stick turns the camera and Cross usually jumps. The touchpad button sends Start. Button actions depend on the game. |
| In-game menus | Press R3 to use the pointer and scroll. Press R3 again to return to the selected controls. |
| Keyboard and mouse mode | Press Options inside Roblox. Left stick sends WASD, right stick turns the camera and D-pad moves the pointer. Square or touchpad sends Space, Triangle or L2 sends E and L3 sends Shift. |

If the left stick moves the pointer when you want to walk, press **R3**
once in the game. If the camera turns but the avatar stays still, try
**Options**. Returning from a game restores Home controls. The next game
starts in gamepad mode when the client supports it.

### Troubleshooting

- **Exit after pressing Cross** — Note the PS4 error code, the last screen
  you saw and the runtime and firmware versions. Before launching again,
  check the end of `/data/cordial-client-probe.log` for a `FAIL` line.
  If there is no new log, mention that in your report. A crash alone
  does not identify a missing client file.
- **Missing or incomplete client** — Check `/data/robdux-weekend.log` in
  1.14 or later, or `/data/cordial-client-probe.log` in 1.11. If the log mentions
  `incomplete client bundle` or `/app0/libroblox.so not found`, run step 1
  with the current installer. In 1.14 or later press Circle to return to the launcher,
  then choose Play again after verification.
- **Connection error at sign-in** — In the latest run in
  `/data/cordial-native-network.log`, repeated `op=dns` entries with
  `error=226` mean DNS timeouts. Check that the console can reach its
  configured DNS server and that the server resolves Roblox hostnames.
  A local FTP connection can work while DNS fails. This log covers multiple
  launches. Check the last group of lines with the same `pid` after a fresh
  attempt. Report whether `op=dns` returned `result=0`, repeated `error=226`
  or a different error. Earlier successes can belong to a different launch.
- **Low FPS or GPU time of 0.00 ms** — GPU time measures how long the GPU
  spends on a frame. The PS4 graphics layer lacks GPU timer queries.
  A zero reading alone cannot tell you whether the GPU is busy. For a useful
  comparison, let the same game load, use the same graphics settings and
  turn the camera from the same spot. Report the game, console model, runtime
  version, selected mode and whether the slowdown persists after loading.
- When reporting an input issue, include the runtime version, the game
  name, whether the pointer moves with the left stick and what happens
  after pressing R3 and Options.

Share only the relevant error code or a short redacted message. Keep full
logs, account details, session files and APKs private.

Updating Roblox in the future only requires dropping the new official x86-64
`.apk` into the installer — no PKG reinstall needed.
