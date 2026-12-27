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

Weekend packages retain native heap redzones and quarantine checks while the
reported shader-loading failures without them remain unresolved. These checks
can affect startup timing; emulator success without them is insufficient to
remove them from console packages. Allocator serialisation and graphics
resource-ownership guards are separate controls.
GL version-query replay is explicitly diagnostic and does not certify GLES3
conformance; it no longer requires per-call GL tracing.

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

The optional `--menu-profile` switch packages bounded native menu timing. See
[menu profiling](../graphics/MENU_PROFILE.md) for measured boundaries and the
unobserved engine image-decoding stage. It does not disable heap guards.

`--disk-shader-cache` selects a disk-only compiler cache and omits the RAM
retention marker. It uses `/data/cordial-shader-cache-v4`, separate from the
previous opt-in cache. Compiler fingerprint, full source, stage, SPIR-V length,
magic and checksum are checked before reuse; invalid entries compile normally.
The package emits `SHADER_DISK_CACHE requested=... ready=...`. This option is
a physical-console test candidate, not a demonstrated white-screen fix.

Native session restore reads the saved `identity.json` directly; the host-only
bootstrap converter is no longer required after a PS4 login. An existing empty
JSON snapshot overrides an old bootstrap (logout tombstone). Snapshotting reads
and validates every domain before writing; null/empty getters or missing auth
cookies cannot erase a previous authenticated jar. Explicit logout and
unauthorized-logout notifications still clear it. Session diagnostics report
only presence flags, never token values. Multi-file writes are individually
atomic, not a transaction across every domain.

## English menu and game-cache clearing (0.97)

The bundled-client menu displays “by Apothic TECH and AI”. Cross starts the
bundled client and Options starts the configured client. The existing external
module tests retain Square, Triangle and Circle.

L1 opens Clear game cache. Cross confirms and Circle cancels. Clearing removes
only /data/robdux-weekend-activity-v2/cache and the current user's dedicated
RobduxCacheV1 and RobduxCacheV2 SaveData slots. Old manually preserved cache
backups remain available. Login/session data and disk shader caches are kept.
The operation runs before the client starts. An incomplete operation displays
an error screen and logs per-volume results, since some files may have already
been removed. The cache for the separately configured client is outside this
operation's scope.

R1 switches the menu music on or off for this launch. The original 16-second
Robdux chiptune is synthesized at package-build time by weekend/chiptune.py
into 48 kHz stereo signed 16-bit PCM. The audio thread closes its stream before
client launch or menu exit. Missing or failed audio is logged and leaves menu
input available.

Host cache-deletion tests exercised nested files, missing paths and links to a
preserved account directory. The exact extracted 0.97 package passed an isolated
shadPS4 menu test covering music toggle, cancelled clearing, confirmed clearing,
repeated clearing, preserved account sentinel and client launch. Emulated audio
used a dummy output device, so audible quality remains a hardware check. The
652-file package extraction audit passed. Physical menu, sound and SaveData
removal remain unverified at this stage.

## In-game frame timing (1.17)

Use the D-pad left and right in the launcher to select Standard, Fast or
Fast+. The selection lasts until the process exits. Standard is the default.
The activity thread passes the selection to the graphics thread only while an
experience is active. The graphics thread switches at a presentation boundary
and rechecks the mode when EGL creates a replacement display.

Fast defers the wait for the accepted VideoOut flip. The driver still checks
completion before reusing that image or submitting the next flip. Fast+ also
uses two recording owners and asynchronous fences. An unguarded GL procedure
limits Fast+ to Fast. See `GAME_FRAMES` in the local client log for actual
settings. `mode=0`, `1` and `2` mean Standard, Fast and Fast+ respectively.

To compare gameplay, create an empty `/data/cordial-runtime-timing` **before**
launch. Wait for the game to finish loading, then turn the camera continuously
with the right stick for one minute. Release the stick. Copy both logs from
`/data` **before leaving the game** because creating a new display restarts
the graphics log. Keep the input log local. Remove the marker and relaunch
to stop sampling.

```sh
python3 ports/orbis/remote/summarize-runtime-timing.py \
  cordial-runtime-timing.log cordial-client-probe.log --seconds 60
```

The report uses complete 30-presentation blocks inside each stick hold,
skips the initial two seconds and the last 100 ms, and excludes loading,
mode transitions and discontinuities. The times measure client presentation
intervals. Nested wall times overlap. Fence wait time alone cannot establish
GPU execution time.

For developer comparisons only, a timing marker whose first line is
`benchmark` followed by a newline overrides the menu choice. Each completed
report checks `/data/cordial-runtime-mode`. Write `flip` or `both` with a
trailing newline for Fast or Fast+. Removing this second file selects Standard.
Ordinary measurement with an empty marker ignores these live switches.

## Runtime release notices

`package-client.py --weekend --runtime-only --version NN.NN` uses the same
version for the SFO, launcher label and `/app0/client-runtime-version`.
Install `qrencode` on the build host to include a QR code. The release
address is printed even when the tool is absent. Builds without the version
file skip the network check.

The launcher requests the [first ten GitHub releases](https://docs.github.com/en/rest/releases/releases#list-releases)
of `NichlasEk/RobduxPs4` over HTTPS. Publish a stable `ps4-v1.17.0` tag
with a non-empty `Robdux-PS4-Runtime-1.17.pkg` asset for SFO `01.17`, for
example. The highest matching version wins. Drafts, pre-releases, Linux
tags and incomplete uploads are ignored. The client never follows a link
from the response. The only variable text in the notice is the version number.

`/data/robdux-update.log` records the result of the last enabled check.
Delete `/data/robdux-release-v1` to refresh on the next launch. See
[update notices](../installer/README.md#robdux-update-notices)
for the opt-out. The host test `release_check_test` also accepts a saved
GitHub releases JSON file for an offline comparison.
