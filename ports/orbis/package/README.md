# Physical PS4 boot candidate 0.01

The newer development client also supports [locally staged external Roblox
data](EXTERNAL_CLIENT.md). This prepared package does not contain that change.

This is a private diagnostic package, not a hardware-qualified release.
Title `RBDX00001`, content `IV0000-RBDX00001_00-ROBDUXBOOT000001`, version `00.01`.
The console was off while this candidate was prepared. No transfer, install,
debugger connection or physical boot has been performed.

## Build and verify

From the Cordial checkout, after building `client_probe`:

```sh
python3 ports/orbis/package-client.py --output build/ps4-boot-candidate-0.01
python3 ports/orbis/verify-package.py build/ps4-boot-candidate-0.01/manifest.json
```

Output must be a new directory. Packaging never recursively copies a run/profile:
only explicit inputs, APK assets and fixed markers are admitted. The proprietary
APK/library remain local under ignored `build/`; do not publish the package.
No desktop cookies, credentials or session are bundled. The generated 512x512
RGB icon is original project artwork made with imagegen on 2026-11-02.

The current SDK's bundled PkgTool fails to locate its .NET runtime here, so the
script uses the working local PacBrew PkgTool with the configured OpenOrbis
create-fself/create-gp4 and support modules. All 618 staged files were extracted
and compared; PkgTool's generated keystone is recorded separately. The exact ELF,
OELF, imports, manifest and PKG SHA256 remain beside the package.

## Evening test

Install **Robdux-PS4-Boot-Test-0.01.pkg** using the existing GoldHEN package
installer. All runtime assets are included; no additional game-data folder is
needed. Before replacing an existing `RBDX00001`, verify its identity and retain
its package. Do not replace unrelated titles.

Enable the existing debugger and FTP, confirm the current IP and firmware.
Historical endpoint: `192.168.32.229`, debugger744, FTP2121. Do not probe9090
with an empty connection or reload a debugger payload if one is already running.
Use the existing sibling tool, starting with read-only commands:

```sh
python3 ../Doom3-Ps4/tools/ps4remote/probe/debug_client.py --help
```

The relative path above is from the RobduxPs4 parent directory; from this Cordial
checkout use `../../Doom3-Ps4/tools/ps4remote/probe/debug_client.py`.
Run `version` and `processes` with a fresh `--journal` under `build/`. Identify
the application by `RBDX00001`, never by the name `eboot.bin` alone. Use current
mappings and this package's exact ELF for addresses; do not reuse earlier PIDs,
stubs, addresses or launch tickets. No kernel modifications are part of this test.

Launch the test icon and observe the first image. The existing probe runs a
**600-second observation interval after Activity setup**, then runs its existing
finalizers. This is not an unlimited play build. Startup failures may exit earlier.
Left stick moves the pointer; see `runtime/pad_pointer.h` for the existing
button mapping. First acceptance is boot + log + image, before login/gameplay.

Collect these from FTP `/data/` promptly, before another launch overwrites logs:

- `cordial-client-probe.log`: startup and failure boundary; first new marker is
  `PASS installed APK CA bundle`, then `BEGIN client main looper observation`.
- `cordial-gl-diagnostic.log` and `cordial-frame-*.ppm`: bounded graphics evidence.
- Relevant newly written frame-profile/runtime logs, matched to this run.

The application provisions its own CA file from `/app0/assets/ssl/cacert.pem`
and creates `/data/cordial-session` with private permissions. Session contents
must stay on the console; never print, attach, or commit them. Quick Sign-in
is the preferred later login test; the desktop Firefox bridge is not included
and there is no claim of working PS4 browser CAPTCHA integration.

If no client log appears, investigate package/system loader/startup first. If
it appears, follow the first actual failure before changing shaders or performance
settings. Native system dependencies were allowlisted but their real-console
resolution and behavior remain unverified. The patched shadPS4 verifier is not
proof that every corresponding system call works on hardware.

## Prepared evidence (2026-11-02)

Package: `build/ps4-boot-candidate-0.01/Robdux-PS4-Boot-Test-0.01.pkg`

SHA256: `dcf9df91730cf262a3820cde13e3ec2d6a589674b3abb9b4dab03b82b217d0bd`

Size: 522,518,528 bytes (498.31 MiB). Extraction: 618 files verified.
Native client build, 87 host tests, Rust release build and 1,885 Rust tests pass
(38 ignored). The extracted package was started under the pinned legacy shadPS4
verifier using an empty profile, without host CA/session provisioning. It created
both directories, saved an empty session and rendered the Roblox sign-in screen.
The 120-second smoke test is intentionally stopped, not a successful full
600-second observation/finalizer test. See `emulator-check.json` and
`first-boot.png` beside the package. Physical PS4 remains pending.
