# Robdux PS4 — Open-Source Release & Installer (Linux & Windows)

**Robdux PS4** runs the official Android x86-64 Roblox client natively on a
jailbroken PlayStation 4 (GPL-3.0-or-later, built on Cordial `v0.37.0`).

No Roblox code, APK, or assets are distributed in this repository or in the
public runtime PKG. Users supply their own official signed Roblox Android
x86-64 `.apk`.

## Upgrade to 1.11

[Download the 1.11 runtime PKG and checksum](https://github.com/NichlasEk/RobduxPs4/releases/tag/ps4-v1.11.0).
If 1.10 already loads your external client, install just the new PKG over
the existing title. It uses the same title ID, client directory and v6 bridge.
The update reduces graphics CPU work and retains the 64 MiB vertex cache budget.

For a fresh installation, get the unchanged installer, `native-flag-names.txt`
and v6 bridge from the [1.10 release](https://github.com/NichlasEk/RobduxPs4/releases/tag/v1.10.0).
Put those three files next to the 1.11 PKG. Use the installer to provision
your APK before launching the runtime. If the startup log says
`/app0/libroblox.so not found`, check that APK provisioning completed and
created `/data/robdux-active-client` on this console.

## Screenshots (Physical PS4 FW `13.52`, Roblox `2.749.0.1427`)

| Boot / Shader Cache | Roblox Home on PS4 | Live 3D Gameplay on PS4 |
|---|---|---|
| ![Boot & Shader Cache](../screenshots/ps4-boot-shaders.jpg) | ![Roblox Home on PS4](../screenshots/ps4-roblox-home.jpg) | ![Live 3D Gameplay on PS4](../screenshots/ps4-ingame-3d.jpg) |

## Runtime and setup files

1. **`Robdux-PS4-Runtime-1.11.pkg`** — Clean open-source PS4 runtime PKG
   (`RBDX00002`, ~45 MB). Loads the user's provisioned Roblox client from
   `/data/robdux/clients/`.
2. **`ps4debug-ng-1.3.5-robdux-bridge-v6.bin`** — Open-source kernel ABI bridge
   (`ps4debug-NG v1.3.5` + Robdux v6 `/proc/self/maps` translator) that resolves
   the ~60-second `reason=304` disconnect by answering Roblox's inlined raw
   Linux `/proc/self/maps` syscalls from the real Orbis kernel `vm_map`.
   - **Firmware-independent single `.bin`** across all PS4 firmwares supported
     by `ps4debug-NG v1.3.5` (**FW `5.05`–`14.05`**, including `9.00`, `9.60`,
     `11.00`, `12.02`, `13.52`, `14.05`): verifies stock `sysents[263]` against
     `sysents[0]` (`nosys`) dynamically without hardcoded firmware offsets.
   - Physically verified on **FW `9.60`** (zero-Roblox `Robdux-PS4-Runtime-1.10.pkg` + `robdux_ps4_installer.py`: `open=1 fstatfs=1 read=29 bytes=109788 lseek=1 close=1`) and **FW `13.52`** (`open=1 fstatfs=1 read=52 bytes=204680 lseek=1 close=1`) with sustained live gameplay past the 60-second `reason=304` deadline. Other firmwares supported by `ps4debug-NG v1.3.5` are untested and welcome community reports.
3. **`robdux_ps4_installer.py`** — Pure Python 3 (zero third-party packages)
   GUI + CLI provisioner for Linux and Windows (bilingual SV / EN).

## Quick Start (Linux & Windows)

### 1. Prepare PS4
- Run **GoldHEN** (required for `kexec` / BinLoader).
- Enable **FTP Server** (port `2121`) and **BinLoader Server** (port `9090`).
- Do **not** load stock `ps4debug` first (the `v6` bridge includes `ps4debug-NG v1.3.5`).

### 2. Run the Installer

Open a terminal in the folder containing the downloaded files.

**GUI mode (Linux & Windows):**
```sh
python3 robdux_ps4_installer.py
```

**CLI mode:**
```sh
python3 robdux_ps4_installer.py \
  --host 192.168.1.100 \
  --apk /path/to/roblox-x86_64.apk \
  --runtime-pkg Robdux-PS4-Runtime-1.11.pkg \
  --bridge-payload ps4debug-ng-1.3.5-robdux-bridge-v6.bin
```

### 3. Install & Play
1. Install `/data/pkg/000Robdux-PS4-Runtime-1.11.pkg` in GoldHEN Package Installer.
2. After each PS4 reboot, load `ps4debug-ng-1.3.5-robdux-bridge-v6.bin` once before launching Robdux — via any of:
   - The installer's **3. Load ABI Bridge (v6)** button (auto-detected if placed in the same folder),
   - Any standard PS4 payload sender (NetCat GUI, PS4 Payload Sender, or `nc <PS4-IP> 9090 < ps4debug-ng-1.3.5-robdux-bridge-v6.bin`), or
   - **Payload Guest** directly on the PS4 (place the `.bin` in `/data/payloads/` — no PC needed after setup!).
3. Launch **Robdux PS4** and play!

### DualShock 4 Controls
- **Home screen / menus:** Left Stick or D-Pad moves the pointer, **Cross (`✕`)** clicks, **Circle (`○`)** goes back.
- **In-game:** Left Stick moves (`WASD`), Right Stick turns the camera, **Square / Touchpad** jumps (`Space`), **Triangle / L2** interacts (`E`), **L3** toggles Shift Lock, **D-Pad** moves the cursor.
- **In-game Cursor Mode (`R3`):** Press **R3** (click Right Stick) at any time to toggle Cursor Mode ON/OFF — releases camera drag and lets the Left Stick smoothly steer the pointer for in-game menus/UI.

Updating Roblox in the future only requires dropping the new official x86-64
`.apk` into the installer — no PKG reinstall needed.
