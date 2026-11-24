# Robdux PS4 handoff — 2026-11-24 (v5 restart handoff written)

Current restart-safe console state, exact artifacts and continuation commands
are in `HANDOFF-2026-11-24-ABI-BRIDGE-V5.md`. The open project objective is in
`PROJECT_GOAL.md`.

This section supersedes the 2026-11-23 pause summary below for `1.00`–`1.07`
storage, lifecycle, ELF protection, Android identity and `reason=304` findings.

## Current status (clean reboot; no Robdux process)

- The user rebooted the console. The old blocked PID 183 is gone.
- Upstream ps4debug-NG 1.3.2 was loaded once for read-only inspection. Firmware
  is 9.60; Receiver `RMTT00001` PID 68 is the only `eboot.bin`; no
  `RBDX00002` process is running.
- A title-verified, read-only sysent snapshot captured slots 257 and 263 under
  `build/sysent-owner-readback/clean-title-verified-2026-11-24T103422Z/`.
  It sent zero writes. Slot 257 has the ps4debug owner shape; slot 263 is the
  stock kernel entry at relative call offset `0x28bb50`.
- The pinned ps4debug-NG 1.3.2 adapter patch is in
  `ports/orbis/abi-bridge/ps4debug-ng-1.3.2.patch`. It preserves foreign-owner
  chaining, gates slot 263 against the measured firmware-9.60 shape, binds the
  fixture to PID plus token, and restores both captured entries while preserving
  the original CR0 value.
- The OpenOrbis physical fixture package is
  `build/kernel-bridge-fixture-001/Robdux-Kernel-Bridge-Fixture-0.01.pkg`,
  SHA-256
  `302d8a996a7b339b2ebf5f78907c3630d26b09b95b37fc01952b7a94fe807864`.
  Its full FTP readback at
  `/data/pkg/Robdux-Kernel-Bridge-Fixture-0.01.pkg` matched this hash. It has not
  been installed or run.
- A clean patched checkout built successfully with upstream's own script in a
  SHA-verified official Ubuntu Base 24.04 environment using GCC 13.3.0 and
  Clang 18. The exact payload is
  `build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v3.bin` (3,172,944 bytes), SHA-256
  `890077761eedc53a8f9469283717619c6024d65ab97419a8707263750fd3ec06`.
  Do not load it over the currently loaded debugger. A user-performed reboot is
  the next physical prerequisite; never reboot automatically.

### ABI bridge physical run 001 — rejected, reboot required

- The preserved v1 bridge payload loaded only after port 744 was confirmed
  closed. Identity and firmware passed, and post-load readback showed wrapper
  handlers in slots 257 and 263.
- Fixture `RBDX00902` PID 68 registered successfully. The host completed 186
  foreign process-list calls through slot 257 without an error.
- The fixture log stopped after `REGISTER carry=0 rax=0`; it never reached
  `OWN_OPENAT`. Both wrapper entries remained active, so rollback did not run.
- Root cause: the adapter packed 32-bit `flags` and `mode` into one argument
  slot, but the kernel syscall argument block uses separate 64-bit slots. It
  read the fixture magic from the wrong offset, declined the request, and
  chained to ps4debug's process-list handler, which blocked on the openat-shaped
  arguments.
- v2 corrects both members to 64-bit syscall slots and was rebuilt in the exact
  Ubuntu 24.04/GCC 13.3.0 environment. Do not retry in the current boot: the
  v1 fixture PID and registration remain active. A user-performed reboot is
  required before loading v2.

### ABI bridge physical run 003 — routing and rollback pass

- Exact fixture 0.02 SHA-256:
  `86b8d2eb92edc84ae6ef8987eaa1b5ac9233f9f3b0061cdafc16ee4a1ceae072`.
- Exact v3 payload SHA-256:
  `890077761eedc53a8f9469283717619c6024d65ab97419a8707263750fd3ec06`.
- PID 69 returned `4242` for its own raw syscall 257. Register, deactivate,
  reactivate and slot-257 restore all returned with carry clear and RAX zero.
- 108 foreign ps4debug process-list calls passed. An eight-second quiet window
  prevented dispatch traffic during slot-257 restoration; debugger reconnect
  and fixture exit then passed.
- Pre-host-restore readback showed ps4debug restored in slot 257 and only the
  bridge control remaining in slot 263. The host wrote exactly 48 stock bytes
  to slot 263 after a second comparison and verified exact readback. Slot 257
  remained byte-identical.
- Evidence: `build/abi-bridge-physical/fixture-run-003/` and
  `build/abi-bridge-physical/v3-safe-monitor-001.json`.
- This proves process routing, foreign-owner chaining, and bounded rollback on
  hardware. The real Linux openat/fstatfs/read/lseek/close sequence and Roblox
  304 outcome remain unverified.

### ABI bridge v4-r2 — full fixture sequence prepared, hardware pending

- Clean Ubuntu 24.04/GCC 13.3 payload:
  `build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v4-r2.bin`, 3,175,120 bytes,
  SHA-256 `ba3f1f4ed78ec184a0707e0c0e895e40433723bcb6093a742211813351996bf3`.
- Standalone package 0.03:
  `build/kernel-bridge-fixture-003/Robdux-Kernel-Bridge-Fixture-0.03.pkg`,
  6,619,136 bytes, SHA-256
  `346a347996179d54d1eb3433d3e71c4965a445d52db96a33cdc63b6a1f2b8fbf`.
  Full FTP readback at `/data/pkg/Robdux-Kernel-Bridge-Fixture-0.03.pkg`
  matched.
- The registered fixture owns the source bytes. V4 routes raw Linux numbers
  `257`, `138`, `0`, `8`, and `3`, reports the resource's own `RBDX` statfs
  type, and binds activation to both PID and kernel process identity. It does
  not claim Orbis has procfs.
- A read-only preflight recorded the exact stock shapes of slots `0`, `3`, `8`,
  `138`, and `263`, plus ps4debug's slot `257`, under
  `build/sysent-owner-readback/v4-preflight-2026-11-24/` with zero writes.
- Hardware execution is pending. Do not load v4-r2 over the currently active
  standard ps4debug; a user-performed reboot is required first.

### ABI bridge physical run 004 — syscall-0 multiplexer measured and recovered

- V4-r2 loaded with its exact hash. Fixture 0.03 recorded successful register,
  `openat` returning 4242, and `fstatfs`, then exited before the first `read`
  result.
- The measured cause is the FreeBSD/Orbis ABI: syscall 0 is `SYSMUX`, handled
  before `sysent[0]`. The first argument 4242 became the indirect syscall
  number, so the v4 slot-0 wrapper was unreachable.
- Because fixture rollback had not run, the crash-recovery tool required the
  exact complete v4-r2 wrapper layout, compared every entry twice, then restored
  slots `0`, `3`, `8`, `138`, `257`, and `263`. Six 48-byte writes passed
  immediate readback. The final read-only snapshot returned 60 processes and
  exact stock/ps4debug shapes. Evidence is under
  `build/abi-bridge-physical/fixture-run-004/`.
- V5-r2 returns descriptor 264. Linux syscall 0 then uses the native multiplexer
  to reach wrapper slot 264 with only buffer and length remaining. The exact
  payload is 3,175,152 bytes, SHA-256
  `f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84`.
- Fixture 0.04 is
  `build/kernel-bridge-fixture-005/Robdux-Kernel-Bridge-Fixture-0.04.pkg`,
  6,619,136 bytes, SHA-256
  `035e5f3638a097b22e28a0f5e844462d68377e123c7426d0fdc137d299032d08`.
  Full FTP readback at `/data/pkg/Robdux-Kernel-Bridge-Fixture-0.04.pkg`
  matched. Installation and physical v5-r2 execution are pending.

### Physical `1.08` result — do not relaunch

- `build/update-108-raw-syscall/Robdux-Guarded-1.08.pkg`
  (`538,116,096` bytes), SHA-256
  `a689e248c52b57bb344fd67b4527fe81cbd7b177ff444d4536f1020dcf9e1368`.
- Built from the exact preserved `1.07` engine `2.748.0.1527`, APK and settings.
  Full package extraction verified all `645` payload entries including the
  generated keystone. Against `1.07`, payload hashes differ only for the new
  `client-raw-syscall-probe` marker, `eboot.bin`, and versioned `param.sfo`.
- Full FTP readback of `/user/app/RBDX00002/app.pkg` matched the package hash.
  The exact installed package launched as PID 183.
- Before loading `libroblox.so`, the probe wrote its `RAW_SYSCALL begin` marker
  and blocked in its first raw call, Linux-shaped syscall 257. It wrote no
  return-value line. A fingerprinted snapshot using the exact
  `client_probe.elf` placed the only thread at `raw_syscall_probe.cpp:29`, the
  instruction immediately after syscall 257, called from `main`. Debugger
  detach succeeded.
- The live console had ps4debug-NG 1.3.2 loaded, which owns custom syscall slots
  257 through 262. The Linux-shaped `openat` therefore collided with that live
  owner and did not return. This run does not measure the original Orbis
  `lio_listio` entry. The system-service close request timed out, an independent
  process inventory still showed PID 183, and the close was not retried. The
  console may require the user to close the app or restart it; never reboot
  automatically.
- Private evidence is in `build/raw-syscall-108-physical/`, and the launch and
  close journals are in `build/remote-control/`. Do not launch `1.08` again.

- **Latest physical PS4 candidate (`RBDX00002`):**
  - `build/update-107-candidate/Robdux-Android-Identity-1.07.pkg` (`538,050,560` bytes, `645` payload entries including generated `sce_sys/keystone`).
  - SHA-256: `1a551759f4a5166463e99481db184822f2d780eb48f6c0527a41f725fe96302c` (full `verify-package.py` extraction check + full FTP readback at `/data/pkg/Robdux-Android-Identity-1.07.pkg` verified).
  - Rollback packages `1.00`, `1.02`, `1.03`, `1.04`, `1.05`, and `1.06` remain preserved in `/data/pkg/`.
- **Resolved in `1.00`–`1.07`:**
  - Startup `"WAITING FOR FIRST FRAME"` 78.5 s stall in `1.04` was caused by `--save-cache` zero-filling + `fsync`ing two app-cache files (`100 MiB` + `63.5 MiB`) on encrypted `/savedata0` (`60,336 ms + 18,150 ms`). Restoring `/data` cache mode in `1.05`–`1.07` reduced allocation to `3.57 s + 1.12 s` with `0` `STORAGE_IO_ERR`.
  - `/data` and `/savedata0` `lstat` `EPERM -> stat` fallback (`ports/orbis/linker/io.c`) + Android `SharedPreferences` + `LocalStorage` roots allow `RbxStorage` SQLite (`rbxstorage::init sqlite multicache dbopencount=1`) to initialize cleanly.
  - All 9 `JNIActivityLifecycleCallbacks` and `ActivityBoundary::update_surfaces` (`nativeAppBridgeV2UpdateSurfaceAppWithPlatformParams` + `nativeAppBridgeV2UpdateSurfaceGameWithPlatformParams`) run cleanly (`surfaces updated app=1 game=1`, `0` `JNI_THROWABLE`).
  - `1.07` enables upstream `patches/0001-map-engine-text-read-only.patch` in `ports/orbis/linker/prepare.rs` (with Orbis `W^X` anonymous `PROT_EXEC` support in `ports/orbis/linker/io.c`), mapping `libroblox.so` `.text` as `PROT_READ | PROT_EXEC` (`RX`) rather than `RWX`, and aligns JNI/User-Agent/`ro.*` system properties to a consistent Android API 33 `android-tablet` Cordial profile (`getPlatformName() == "Android"`, `isTablet == true`).

## `reason=304` (`AndroidAnticheatKick`) root-cause analysis: observed facts vs inference

### Observed facts
1. **Consistent ~60.5 s per-connection server disconnect on physical PS4:**
   - Across five instrumented physical PS4 captures on engine `2.748.0.1527`, `reason=304` (`ID_DISCONNECTION_NOTIFICATION`, `connectMode: Peer Disconnected`) arrived at:
     - `1.03`: `60.59 s` and `60.76 s`
     - `1.04`: `217,723 - 157,291 = 60,432 ms` (`60.43 s`)
     - `1.05`: `107,554 - 47,070 = 60,484 ms` (`60.48 s`)
     - `1.06`: `110,247 - 49,688 = 60,559 ms` (`60.56 s`)
     - `1.07`: `101,094 - 40,576 = 60,518 ms` (`60.52 s`)
   - `cordial-native-network.log` recorded `0` socket errors (`SO_ERROR=0`) and active RakNet + 1 Hz ping UDP traffic up to the server's disconnect packet.
2. **Zero post-startup `libc` boundary or `__system_property_get` calls:**
   - `1.06` and `1.07` `BOUNDARY_TRACE` (`open`, `fopen`, `stat`, `lstat`, `statvfs`, `access`, `readlink`, `opendir`, `syscall`, `prctl`, `sysinfo`, `ptrace`, `waitpid`) recorded **zero** `libc` calls to `/proc`, `/sys`, `/dev`, `/etc` or `syscall()` after startup (`11.19 s` in `1.06`, `13.09 s` in `1.07`).
   - `1.07` `PROP_TRACE` recorded **zero** `__system_property_get` calls from `libroblox.so`.
3. **Upstream direct measurement (`docs/vr/dynarmic-design.md` §9.6):**
   - Under `cordial-guest` (`CORDIAL_GUEST_SVC_LOG=1`), upstream observed a worker thread inside `libroblox.so` executing 77 **inlined raw Linux syscalls** (not calling the `libc.so` `syscall()` import) ~62–67 s after joining: `openat(AT_FDCWD, "/proc/self/maps", O_RDONLY)` -> `fstatfs(fd, ...)` -> `read` (x36) -> `lseek(fd, 0, SEEK_SET)` -> `read` (x37) -> `close(fd)`.
   - Upstream observed that when `openat` returned `ENOSYS`, or when `openat` succeeded but `fstatfs` returned `ENOSYS`, the process did not crash and **the server disconnected the client at ~67 s with `reason=304`**. Once both mapped to the host Linux kernel's real `/proc/self/maps` and `fstatfs`, 6/6 300-second runs succeeded without `304`.
   - Upstream also observed in its control (`docs/vr/dynarmic-design.md:1098-1101`) that the check does not run in every session (1 stop in 2 in control), matching why isolated physical PS4 runs (`0.94` at `230 s`, `0.96` fresh-cache run) could occasionally exceed 60 s without proving immunity.
4. **Why Linux (`Cordial`, `Sober`, and `shadPS4` on Linux) differs from native Orbis OS:**
   - Real Android runs on a Linux kernel with Linux syscall numbers and real `procfs` (`/proc/self/maps`). On a Linux desktop (including `shadPS4` executing unpatched `x86_64` guest instructions on a Linux host), raw Linux `x86_64` `syscall` instructions (`257` = `openat`, `138` = `fstatfs`) execute directly against the real Linux kernel and read the process's real `/proc/self/maps` (`r-xp` when `0001-map-engine-text-read-only.patch` is applied).
   - Native PS4 Orbis OS runs a **FreeBSD 9-derived kernel**. The installed OpenOrbis syscall table identifies `257` as `lio_listio` and `138` as `utimes`, not Linux `openat`/`fstatfs`; Linux `procfs` (`/proc/self/maps`) does not exist. Exact raw return values and carry flags remain a physical measurement for the opt-in probe.

### Inference (`INFERRED`) and architectural boundary
- **`INFERRED`:** Because `libroblox.so` is never disassembled, patched, or hooked (`AGENTS.md`, `ADR-001`), the exact raw `syscall` instruction site in `2.748.0.1527` (`x86_64`) on physical PS4 is **inferred** from upstream's §9.6 `svc #0` trace, our identical ~60.5 s `reason=304` timing across `1.03`–`1.07`, zero post-startup `libc`/`__system_property_get` activity, and the Linux-vs-Orbis kernel ABI split.
- **Hard boundary on native Orbis OS:** Under `AGENTS.md` and `ADR-001`, we must not patch or hook `libroblox.so`, intercept anti-cheat/integrity checks, or fabricate a synthetic `/proc/self/maps`. Native Orbis OS has no real Linux `procfs` to expose honestly; running on PS4 Linux provides a real Linux kernel, whereas a native Orbis `.pkg` remains blocked at `reason=304` whenever the server activates the ~60 s check.

---

# Robdux PS4 handoff — PAUSED, 2026-11-23

This section is the current resume point and supersedes the historical entries
below. The user explicitly paused work. Do not restart tests, deploy, clear any
cache or touch the console until the user resumes.

## Outcome and priorities

Robdux can enter an actual experience on a physical PS4, but three problems
remain unresolved: intermittent error 304, angle-dependent black graphics, and
Leave/exit sometimes freezing or crashing. Do not describe any of these as fixed.
The latest user test could NOT reproduce the same black graphics in a visible
shadPS4 window. This is negative evidence from this test, not proof that the
emulator cannot reproduce it. No exact camera/scene parity was established.

The user's requested English launcher, cache-clear controls, credit and original
cracktro-style music are implemented in 0.97 and delivered by FTP. Hardware
installation, sound and native SaveData deletion still need testing.

## Workspace and preservation

- Repository: /run/media/nichlas/Kingston1TB/RobduxPs4/cordial (parent is not the Git root).
- Branch main, HEAD at pause: 16b2af2890c67b89b83d5a3b97db01a33b647c89.
- origin: https://github.com/NichlasEk/RobduxPs4.git; upstream: https://github.com/luohoa97/cordial.git.
- Large dirty working tree and modified third_party/libjnivm predate this pause.
  Many runtime/graphics/menu improvements are NOT represented by HEAD alone.
  Do not reset, clean, blindly stash or commit everything. Inspect scoped diffs.
- No commit or push was made for this pause. Existing packages are the exact
  comparison artifacts; rebuilding from the dirty tree is a different candidate.
- Private logs, account/session state, screenshots, downloaded assets and APKs
  stay local. Never print credentials or commit raw captures. Preserve both
  current and backup caches. The user wants vertex fixes retained as defaults.
- Read AGENTS.md; prefer Cordial MCP when applicable. Its Linux client control
  does not drive the native Orbis launcher/shadPS4; the existing file-command
  bridge is used for those tests. No Roblox code patching or integrity bypass.

## Exact artifacts — do not substitute an earlier candidate

0.96, the physical graphics baseline and emulator comparison:

- build/update-096-release/Robdux-Guarded-0.96.pkg
- SHA256 f37b121e7f92fb40d2bb3158593b04ee5f530ce31fe3cf4147421d26dc69db17
- FTP: /data/pkg/Robdux-Shared-File-Mapping-0.96.pkg (earlier full readback verified).
- manifest.json and extraction-check.json in build/update-096-release.
- Other update-096, update-096-final and update-096-verified candidates were
  superseded. Do not pick one by filename or timestamp alone.

0.97, new launcher/cache-clear candidate:

- build/update-097/Robdux-Guarded-0.97.pkg, 537985024 bytes, 652 payload files.
- SHA256 6e19bcf38a40bec6395dd1a39b79cb195cfeefd97b21d4ed2653245f0c713c55
- FTP: /data/pkg/Robdux-Menu-Cache-Chiptune-0.97.pkg, full readback verified
  during delivery. Not confirmed installed/tested on physical console.
- build/menu-097/build-candidate.py, package.log, verify.log, test-menu.py,
  test-menu.log and menu-artwork.png contain the build and launcher evidence.

Hashes above were checked against current manifests at pause; delivery status
comes from the completed delivery, not a new console check during the pause.

## 0.97 implementation and limits

ports/orbis/package/weekend/menu.cpp and assets.py provide English text and
exact credit "by Apothic TECH and AI". L1 opens Clear Game Cache confirmation,
Circle cancels, Cross confirms. R1 toggles music. Music stops before launch.
chiptune.py generates an original 16-second loop; music.h streams 48 kHz stereo
PCM via AudioOutput. This is original generated music, not an imported track.
SFO still says "Robdux - Helgtest"; English conversion covers the launcher UI.

cache_clear.h targets only /data/robdux-weekend-activity-v2/cache and this
app's RobduxCacheV1/V2 SaveData. Recursive cleanup does not follow symlinks;
missing SaveData is accepted, partial failure is reported. Login/session,
shader cache and named A/B backup directories are preserved. The separately
configured client's /data/cordial-activity/cache is NOT covered. Do not claim
that the button clears every Roblox storage location or fixes 304.

Tests passed for recursive/missing/symlink/account-sentinel cases and the exact
extracted package's toggle/cancel/clear/repeat/launch flow in shadPS4. Native
SaveData deletion and audible playback remain physical-test gates.
client_probe.cpp recurring cache checks now use mode 0666 on SaveData, as the
startup check already did. This fixes false diagnostic failures after startup;
it is not a demonstrated fix for 304.

## Graphics: strongest physical evidence

Exact 0.96, one uninterrupted PID 77 session in Build a Keyboard!, after a
fresh activity cache. Rotating the character/camera produced black world and
avatar silhouettes plus dense horizontal bands; rotating back right restored
colour and removed the bands. HUD stayed legible. These were stable paused
VideoOut reads, not torn unpaused framebuffer reads. Each pause was about
1.2 seconds and the debugger detached successfully.

Private evidence under build/cache-ab-first-playing-zo789z1_:

- display-1795436540493795417/frame-0.png: black, frame 4033.
- display-1795436567786971027/frame-0.png: black, frame 4546.
- display-1795436589893530489/frame-0.png: clean, frame 5026.

Prioritise rendering state, depth/shadows, uniform/resource sampling and
synchronisation as hypotheses. None is isolated. Fresh cache did not prevent
this defect. That does not establish that all cache/resource contents are valid
or that graphics and 304 have no common cause.

## Latest emulator test, and shutdown state

build/graphics-096-emulator/test.py verified the exact 0.96 package and all
646 payloads, copied an isolated stage and added only client-control. Separate
profile lives in build/graphics-096-emulator/profile; login was copied privately
from ~/.local/state/robdux-ps4/session. Initial Xvfb run reached first presentation
in 31.741 s and entered Build a Keyboard! via recent games. Daily rewards appeared.
No proven reproduction of physical black geometry was recorded.

At the user's request, the hidden run was stopped using its done sentinel and
the same stage/profile/cache relaunched in a visible Wayland window, workspace 2.
The user tried it and reported not getting the same defect. The visible session
is already stopped at pause: systemd unit was inactive and then collected;
no live MainPID. Its termination cause was not established. Do not call it a
clean game exit based only on that status. The hidden run result.json records
returncode 0 and 2301 final presentations. Visible final sampled counter: 1065
presentations, 9274 polls, 393 input events; not a performance measurement.

Evidence:

- build/graphics-096-emulator/run.log and result.json: hidden harness.
- before-visible/: preserved guest logs before restart.
- visible.log: visible emulator stdout/stderr.
- profile/shadPS4/data/: latest guest profiling/resource/disconnect logs.
- snapshot.py and window.png: hidden X11 screenshot helper and last image.
  This helper is NOT a Wayland screenshot tool.
- PAUSE-STATE.json and git-status-at-pause.txt: pause inventory.

Both runs were bounded by MemoryMax=6G, MemoryHigh=5G. Do not launch another
unbounded emulator. Visible process used build/emulator-fd-build/shadps4-buffer-fault-wide,
SDL_VIDEODRIVER=wayland, and redirected all three XDG data/config/cache roots
into this profile. Unit name was robdux-graphics-visible-096.service. Reuse only
one process per profile. The old hidden harness cannot simply rerun in the same
root: stage/profile creation assumes fresh destinations, and done is present.

## 304, cache and storage: facts versus hypotheses

304 is named AndroidAnticheatKick in the archived official ConnectionError enum.
Upstream Cordial's docs/HANDOVER.md describes approximately 60 seconds per
server connection, including on Linux. Longer total experience times can include
teleports/new connections. Do not label this a proven texture timeout, disk-full
error, missing local file or a solved problem merely because one run lasted.
Sources and earlier measurements are in ports/orbis/CLIENT-UPDATES.md.
No integrity bypass is part of this work; investigate truthful platform behaviour.

Real storage bugs were found and fixed independently:

- Native SaveData file create mode 0600 returned EINVAL; 0666/0777 worked.
  Own-process tests wrote/read/verified 64 KiB and free blocks changed
  8146 -> 8144 -> 8146 after cleanup.
- 0.95 still got 304 at 63.05 s with measured positive available capacity
  (~146 MiB after 100 MiB allocation). Free-space reporting alone did not solve it.
- SaveData V1/V2 later both returned BROKEN (0x809f000f). Long-lived mount and
  crash recovery need review; no demonstrated lifecycle fix exists yet.
- 0.96 adds writable shared file mappings and msync in runtime/mapping.cpp,
  including access-mode validation and retained read-only promotion guards.
  Emulator native probe passed at build/orbis-loader-opt/emulator-runs/run-ksbn3wtp;
  earlier host mapping tests passed. Current memprof-storage errors disappeared
  from captured context, but 304 and graphics defects remained.

Fresh-cache test on 0.96 preserved the old activity cache at:
/data/robdux-weekend-activity-v2/cache-before-ab-1795436086922017231
and created an empty replacement. Account/shader state was untouched. Native
fingerprints and zero presentations/inactive Activity were checked before mutation.
Script/journal: build/cache-ab-096/prepare.py. It refuses clearing a running client.
Both SaveData mounts were BROKEN, so this run really used activity fallback.

Fresh cache allowed extended gameplay, including the reversible graphics defect.
Leave then stalled at 8407 presentations while polls continued. Evidence:
build/leave-096-mtdhl4ql (29-thread sample, no proven deadlock owner).
After console and Roblox restart following the crash, the user got 304 twice.
build/cache-ab-late-304-g2lm2_8x records first 304 63.354074 s after experience
start. Monotonic clocks reset and presentation count was 1008: these are NOT
one uninterrupted Leave session. Persistent cache/crash-recovery is a plausible
hypothesis, but restart/session changes confound causality. Preserve old and newly
filled caches; inventory/readability/hashes before any controlled comparison.

## Resume plan, in order

1. Ask which physical test the user is ready for; do not auto-resume after pause.
   Re-read this section and CLIENT-UPDATES.md, verify current tree and console.
2. Preserve exact 0.96 for graphics comparisons. 0.97 is available for launcher
   and cache-clear testing, but installing it changes the executable and must
   be recorded. Keep login and cache backups. Do not claim a hardware pass yet.
3. For graphics, use the captured physical black/clean views as the reference.
   The visible emulator attempt did not reproduce it. Establish same experience,
   scene, asset-loading state and camera angle before comparing renderer data.
   Prefer bounded instrumentation in our bridge (state/resource/depth/indices)
   with minimal timing disturbance. Change one factor and retain rollback.
4. For 304, separately log join/connection transitions and actual selected cache
   backend. Compare fresh versus reused cache with the same executable and
   experience, while preserving inventories and capturing before restart.
   Do not infer per-connection age from total experience time.
5. Review SaveData mount/unmount and crash recovery; test native errors truthfully.
   Apollo's brief mount/write/unmount is a comparison, not a proven solution.
6. Revisit Leave completion separately; a frame counter stalled with advancing
   polls and one stack sample is insufficient to name the blocking owner.
7. Update the docs with measured outcomes. Commit/push scoped verified changes
   only when requested, preserving unrelated dirty work and proprietary artifacts.

## Console/debugger procedures

See ports/orbis/remote/README.md and /home/nichlas/ps4-remote-devkit.
Last known console IP 192.168.32.229, FTP 2121, ps4debug 744, BinLoader 9090.
These are historical addresses; rediscover process IDs, mappings and fingerprints
before any call/write. PID 77 is NOT a reusable current identity after reboot.
Do not probe 9090 with an empty TCP connection; that can consume the receiver.
If debugger is absent and user has resumed, the existing payload loader is:

    python3 /home/nichlas/ps4-remote-devkit/tools/ps4remote/probe/debug_client.py load

It uses the pinned ps4debug-ng-1.3.2 payload; instructions/journals are in remote
README. Do not ask the user to manually start something that the authorised
remote workflow already handles. No console changes were made during this pause.
For screenshots, adapt the existing capture-paused.py to the actual executable,
verify VideoOut metadata and always detach in finally. Do not reuse old addresses.

---

# Historical handoff entries (superseded by the pause section above)

## 2026-11-22: 0.67 cache-off comparison installed and running

Exact `build/cache-off-client-v1/Robdux-Shader-Cache-Off-0.67.pkg` uploaded and
full transfer/installed readback matched SHA256
`c262d5e561ef7dc98333ca9acf21451114fc175a3a6c74a2a4a3c5138ee1fd93`,
524091392 bytes. BGFT1253 bits403/error0/fullbytes. Launch ticket32 collected,
PID137 in this uninterrupted boot; rediscover/fingerprint before later use.
Fallback command consumed. Current run has no first presentation yet.

Read-only exact-ELF verification confirms session_cache_enabled=0,
session_cache_bytes=0, cache_hits=0, cache_writes=0 at startup. FTP confirms both
packaged session marker and /data disk-cache enable marker absent. Cache listing
remains1331 entries with the exact before/after listing fingerprint. No cache
files, saves or unrelated settings were modified by tools. Heap guard enabled
header verified. Program/ELF byte-identical to0.66; only SFO and removal of the
session-cache marker changed, retaining menu profiling and heap diagnostics.
Evidence: `build/cache-off-067-physical/` (launch, cache-state-started,
cache-preservation-before/after, installed readback via remote-control journal).

Visual outcome pending after loading: ask whether the white view/blue artifact
returns. Do not call it fixed merely because cache-off is verified. Note0.66
baseline had session enabled and11MB populated but ZERO cache hits, so a stale
cached result was not observed; this off test also removes cache allocations.
0.66 exact package retained for reversing the comparison; disk marker was
already absent and needs no restoration. Earlier delivery-in-progress notes
below are historical and superseded by this section.

## 2026-11-22: authorised shader-cache-off A/B delivery in progress

User reports this white/blue startup symptom resembled an earlier cache issue
and authorised a cache-bypassed comparison with diagnostics retained.
Physical 0.66 currently has disk-cache enable marker ABSENT, 1331 cache directory
entries retained, session_cache_enabled=1, session_cache_bytes=11118718, but
cache_hits=0/cache_writes=0 (1412 misses,682 compiles,48 links). Thus reusing a
cached shader was not observed in this current white-view run. Memory cache
population/allocation effects are still part of the proposed off comparison;
do not present the cache as an established cause.

Candidate: `build/cache-off-client-v1/Robdux-Shader-Cache-Off-0.67.pkg`,
SHA256 `c262d5e561ef7dc98333ca9acf21451114fc175a3a6c74a2a4a3c5138ee1fd93`,
524091392 bytes. Exact ELF and eboot are byte-identical to 0.66. Only SFO changes
and removal of `client-session-shader-cache` differ in payload; 628-file
extraction verified. No source/rendering policy/guard changes. Disk marker is
already absent and no disk-cache files or settings are modified. The prior
0.66 logs are saved under `build/cache-off-067-physical/baseline-066/`.
Read-only baseline counters and cache listing fingerprint are saved beside them.

Upload/preflight currently in progress via preflight-cache-off-client-v1.py.
Do not assume installed yet; inspect the one-shot replacement and launch journals.
After installation/launch, use cache-state.py with a fresh output path to confirm
session_cache_enabled=0 and hits/writes stay0; check disk marker still absent and
cache listing unchanged. Visual acceptance of cache-off remains pending.

## 2026-11-22: 0.66 physical timing identifies buffer-map cost; white view reported

User asked to measure and then reported a white image, pointer and rotating
blue artifact. No screenshot was available: screenshot requests are gated on
GL tracing, which is off; no request was queued or tracing enabled. Frames
continue advancing. No confirmed game start; helper log still only reports
start_notifications=0 loaded_notifications=1. Treat the visual symptom as
unresolved, separate from a proven timing bottleneck.

Fresh evidence: `build/menu-profile-066-measure/findings.json` and timestamped
log directories, plus read-only buffer metadata samples. Approximately one
minute of graphic reports shows ~6-7 presentations/s, ~42 s total in buffer_map
plus buffer_unmap, and ~0.09 s texture work. No socket bytes moved in the matching
runtime window; this does NOT rule out pending network requests. The matching
render-thread futex completed wait is small, unlike earlier sparse stack
observations. Current input count stayed at1: this is the current view, not an
active-input gameplay FPS benchmark. Inclusive nested phases must not be summed;
map/unmap are separate operations on the same owner thread.

Twelve read-only metadata snapshots from exact fingerprinted0.66 found 240000-byte
maps with access=0x0a (WRITE|INVALIDATE_BUFFER). ps4gl-map.inc always copies old
bytes into staging even for these discard mappings; end_buffer_mapping copies
back on commit. Skipping the old-data copy for valid write-only invalidating
maps is a concrete next optimisation candidate. Preserve read maps and explicit
flush semantics, test untouched bytes/out-of-range writes, compare against the
current exact package. It is NOT demonstrated to explain the white/blue visual
symptom. No code, marker, package or process policy changed during measurement.
Heap guard log contains enabled header and no violation records.

## 2026-11-22: 0.66 installed and running; physical measurement activation verified

Exact `build/menu-profile-client-v3/Robdux-Menu-Profile-0.66.pkg` uploaded,
full FTP readback and installed readback match SHA256
`ea8bd2d83468ef111014fdfd8c9808c390b4e92cb8dbc75941c401ca4205ee12`,
524156928 bytes. BGFT1251 finished bits403/error0/fullbytes. Receiver local slot
released only after verification. Launch ticket29 collected, live PID134 in
this boot (rediscover/fingerprint later). Fallback command consumed.

Physical evidence `build/menu-profile-066-physical/activation.json`: runtime
profile header exists (124 bytes), graphics profile FLIP_INITIAL exists (22
bytes), graphics activation logged, heap guard log explicitly enabled. This
resolves 0.65 marker detection failure using fopen. Activation is verified,
not yet complete timing reports or a visible client menu. At initial sample:
loading_frames=1, loading_count=0, client presentations=0. Startup remains in
progress. Read latest samples/result and retrieve fresh logs before diagnosis.
No savedata/cache removal. Exact0.64 and hardware-accepted0.56 retained locally.

0.65 was installed and launched during this authorised delivery, but its
access-based profiling checks stayed disabled physically; do not restore it as
an instrumented build. 0.66 is the current correction. User has renewed consent
for console testing; earlier unavailable-user note is superseded for this task.

## 2026-11-22: 0.65 physical activation failed; 0.66 correction in delivery

User explicitly authorised upload, installation and launch. Exact0.65 was FTP
and installed readback verified, BGFT1249, PID131, launch ticket26 collected.
Fallback selection was consumed. However neither measurement log was created:
physical read-only check found graphics menu_profile=0/frame_profile=null,
although FTP verified the packaged marker exists (2 bytes). Emulator success
had not proved physical marker detection. Do not use 0.65 for measurements.

0.66 changes only the new marker checks to fopen, matching existing startup
markers, and reports log-open failures explicitly. Runtime header is flushed
immediately. Artifact `build/menu-profile-client-v3/Robdux-Menu-Profile-0.66.pkg`,
SHA256 `ea8bd2d83468ef111014fdfd8c9808c390b4e92cb8dbc75941c401ca4205ee12`,
524156928 bytes. Native build, fresh menu_profile host test, exact629-file
extraction passed. Upload/readback preflight currently in progress. Inspect
replacement-preflight-menu-profile-client-v3.json and subsequent journals
before acting. 0.64 and0.56 remain retained rollback artifacts.

## 2026-11-22: 0.65 menu measurement candidate prepared, not installed

User authorised preparing the next measurement build after ending interactive
console testing. Candidate: `build/menu-profile-client-v2/Robdux-Menu-Profile-0.65.pkg`.
SHA-256 `b36d977f1e2d85f6f273a7d262487da2276898e56db656813ce8531c8fff5d7d`,
524156928 bytes. Exact extraction verified 629 files/SFO. Payload differs from
0.64 only by eboot, SFO and `client-menu-profile`. Heap guard marker unchanged.
`build/menu-profile-client-v1` is an earlier local build, superseded before any
emulator/physical acceptance; use v2 only. 0.64 remains installed on PS4.
No FTP staging, installation, restart, memory write or input was sent to PS4.

New runtime/menu_profile.c uses fixed atomic per-thread wait counters, latest
notifying-thread/time and native socket I/O bytes/errors/durations. Reports
share a monotonic clock with graphics phases. Native futex semantics are
unchanged; enabled timing adds clock/counter overhead. 64 lifetime thread slots,
explicit overflow, max 1800 one-second runtime reports. Frame reports use
30 presentations or one elapsed second after at least one new presentation.
They stop after 4096 reports. The dedicated mode suppresses API clocks and
bypasses the old live graphics-policy polling, preserving 0.64 rendering flags.
ETC2/S3TC conversion has its own phase. Closed-engine image decoding and per-HTTP
request latency remain unobserved; socket traffic cannot be labelled per image.
See `ports/orbis/graphics/MENU_PROFILE.md` for all scope/interpretation limits.

Validation: native client link passed; 26 targeted host tests passed, followed
by fresh menu_profile/android_futex passes after latest-waker addition. New
profiling fixture passed ASan/UBSan. Exact v2 PKG Wayland shadPS4 run used a 13 GiB
MemoryMax, MemorySwapMax=0 scope. First present 15.872 s, final observed 94;
this is emulator startup, not physical speed. Both logs parse: 26 wait slots,
8 graphics reports, received network bytes advance, latest-waker fields populated,
API clocks suppressed, heap guards enabled, no GL/Vulkan command trace files.
Emulator process exited cleanly and no test session remains.
Evidence: `build/menu-profile-065-emulator/{result.json,log-validation.json,timing-summary.json}`.
Exact ELF/source snapshot in candidate directory; shared dirty worktree preserved.

Next hardware test, when user is available: install this exact v2 package with
existing verified replacement procedure, preserve saves/cache and rollback0.64
(or hardware-accepted0.56), let user reproduce slow menu images with continuous
input, retrieve only cordial-menu-profile.log and cordial-frame-times.log.
Run `ports/orbis/remote/summarize-menu-profile.py <local-log-directory>`.
Correlate input, socket activity, current render-thread wait/last waker, texture
conversion/upload and presentation gaps. Do not call instrumentation a speed fix.

## 2026-11-22: game start not established; user ended interactive testing

User reports the menu remains/stalls and images load too slowly; they have
stopped testing. Do not request another interactive trial or restart the app
without renewed availability. No game-start acceptance.
Evidence: `build/game-064-transition/summary.json`, counter samples, sanitized
heartbeat/looper signals and 12 symbolicated snapshots. Render thread waited
in 11/12 snapshots; one buffer copy. Only two new presentations in the observed
transition window, shader compiles/links unchanged. The interval includes short
debugger stops, so it is not a performance benchmark. All attachments detached.
Main loop continued receiving input. No new experience-start notification
was observed. Slow menu-image appearance could involve asset retrieval,
decode/upload, or render wakeup; no causal stage has been isolated yet.
No package replacement, marker change, process-memory write or restart occurred.
Heap diagnostics remain enabled. Continue with offline analysis before asking
for more user effort. The app is left running on the console.

## 2026-11-22: active-input menu slowness confirmed physically

Following user-confirmed continuous pointer motion, physical 0.64 PID 128
remained very slow. Evidence: `build/menu-064-active/summary.json`, input log
snapshots, unpaused counters, and 12 symbolicated stack snapshots.
Unpaused counter window: 22 presentations in 24.283 s (approximately 0.91/s).
The surrounding 33.662-second log window recorded 527 new pad input events.
These windows differ; do not quote their durations as identical. Shader compile
and GL link counts did not change. All debugger snapshots detached before this
unpaused window. In the separate active-input sample set, render thread waited
in condition/futex code in 10/12 snapshots; two were buffer copies (map/unmap).
No GPU compiler or cube packing occurred in this sample set.

This supersedes interpreting the current menu slowness as merely no input.
Input reaches the platform dispatch, but correct engine wakeup/frame scheduling
is not established. Investigate wait/wakeup and frame scheduling next; waiting
stacks are not CPU percentages, proof of GPU saturation, or proof of a specific
lost wake. Detailed frame timing is still disabled in 0.64. No memory, marker,
package or runtime policy changes were made; heap diagnostics remain enabled.

## 2026-11-22: further menu sampling distinguishes idle from active input

Physical 0.64 remains running, diagnostics unchanged. Evidence:
`build/menu-064-deep/{summary.json,heartbeats.json,symbolicated.json,samples.jsonl}`.
24 additional bounded snapshots all detached. Render thread: 17 condition/futex
waits, 4 memcpy via glUnmapBuffer, 1 texture lookup, 1 validate_instances,
1 collect_targets. No cube packing or GPU compiler in this later sample set.
Read-only context offsets came from the exact installed ELF's DWARF.
Texture cache stays at 50,318,080 bytes with a 64 MiB budget. Detailed profile
counters are gated off; their zero values must NOT be interpreted as no work.

Heartbeat log shows input_events stays at 42 throughout these later tests.
The earlier 41 added input events arrived while presentations stayed at 3.
Thus neither the earlier 5 presentations/22 seconds nor the later approximately
one presentation/second establishes active-input menu FPS. The later waits and
regular updates are consistent with idle throttling, not proof of GPU saturation.
User was asked to continuously move/scroll; active-input confirmation remains
pending. No injected input, memory changes, marker changes or restart performed.
Detailed per-frame timing still requires an instrumented run. Do not promote
sparse stack counts to milliseconds or CPU percentages.

## 2026-11-22: physical 0.64 menu sluggishness sampled

User confirms the menu is visible but very slow. Read-only measurements of
fingerprinted 0.64 PID 128 are saved in `build/menu-064-physical/`.
Twenty-four short register/stack snapshots all detached successfully.
First 12 render-thread snapshots: 9 GPU shader compiler (Mesa NIR validation,
optimisation, ACO), 1 GL link wait, 1 uniform upload, 1 cube texture packing.
Later 12: 6 futex/condition waits, 2 cube texture packing, 1 GL link memset,
1 command submission, 2 external/unresolved. These are sample counts, not
CPU-time percentages. Initial texture-only suspicion was superseded by the
full sample set. There is no evidence here that heap scanning dominates menus.

In a 22.225-second interval before debugger attachment, presentations advanced
31 -> 36 while GL compiles stayed at 682 and links at 80. Input cadence was not
controlled, so this is observed presentation progress, not gameplay FPS.
The heap guard log confirms it remains enabled; allocator_serialized is zero.
Frame timing instrumentation is absent in this package (no frame-times log).
No package, marker, process memory or graphics policy was changed for this test.

Next discriminating work: instrument per-frame CPU phases and wait durations
with controlled user input, inspect GPU compiler caching/validation cost, and
measure repeated cube-texture snapshot construction. Wait stacks alone do not
prove deadlock or GPU saturation. Preserve diagnostics and exact 0.56 rollback.

## 2026-11-22: physical 0.64 first presentation measured; TV confirmation pending

0.64 is installed and fully read back on PS4, SHA-256
`a75fa04eebc9ae376b6a9daf5bf6c4362296830c5780006d9a7f5690f8a72e02`,
524091392 bytes. Artifact: `build/guard-fast-client-v1/Robdux-Guarded-Fast-0.64.pkg`.
BGFT task 1247 completed (bits 403, error 0). Fresh launch ticket 23 was
collected successfully; current process in this boot is PID 128. Rediscover
and fingerprint it before any later action. Savedata and shader cache preserved.

The user explicitly wants physical debugger measurements and reminded us of
shader-loading failures when heap diagnostics were removed. Keep diagnostics
on. 0.63 was built, emulator-tested and FTP-staged as a control, but NOT
installed; do not promote it. Weekend packaging still enables heap guards.

Physical 0.62, PID 125, was sampled before replacement. Of 15 short debugger
snapshots during shader counts 598-619, ten found the shader worker in evict
and one in check. Lookup-table sampling found mean 1.04 probes, max 4. These
are sparse stack observations, not CPU percentages. 0.62 was still linking
(682 compiles, 42 links, zero cache hits/presents at last sample) when closed.

0.64 checks every byte using bounded word comparisons instead of a scalar
byte loop. Redzones, poisoning, 32 MiB/4096-entry quarantine, ownership and
allocator locking remain intact. It differs from 0.62 only in eboot and SFO.
Native build, 23 relevant host tests, ASan/UBSan guard fixture, 628-file package
extraction and Wayland shadPS4 startup pass. The guard test checks every changed
byte up to 97 bytes, unaligned tails and an inaccessible following page.

First physical interval result: 0.62 shaders 92-218 took 124.372 s; 0.64 shaders
94-220 took 60.866 s, both 126 completions, approximately 2.04x throughput.
Both have diagnostics enabled and cold compilation. This is not whole-startup
or gameplay performance. The bounded observer completed: first client presentation
at epoch 1795366882.888103, 719.597 seconds after the fallback selection was
queued (727.653 seconds after observer attachment). This is approximately
12 minutes for this cold physical startup, not an emulator measurement.
At that point: 682 compiles, 61 links, loading_done=1, allocator_serialized=0.
Only one presentation was recorded during the following ten seconds, so this
does not establish sustained rendering or a visible menu. TV confirmation was
requested and remains pending. Evidence:
`build/guard-fast-064-physical/{samples.jsonl,result.json,selection.json}`.

Permanent callback relay installed at
`/etc/systemd/system/robdux-debug-callback.service`, enabled and active. It runs
socat as nichlas with only CAP_NET_BIND_SERVICE: PS4 192.168.32.229 -> host
192.168.32.88:755 -> localhost:1755. Other source addresses are denied (tested).
No global unprivileged-port policy or Python capabilities were changed.
`ports/orbis/remote/sample-registers.py` now fingerprints the exact ELF, uses
the relay, samples without waiting for the deliberately suppressed SIGSTOP
interrupt, and detaches in finally. Verified on both physical 0.62 and 0.64.
Admin access was explicitly authorised for the host relay; no passwords stored.

All source changes remain local and uncommitted alongside earlier work.
Exact 0.56 remains available for rollback. Do not reset the dirty submodule.

## 2026-11-22: post-reboot version-query regression fixed in 0.62

The workstation now runs kernel `7.3.5-arch1-1`; loaded NVIDIA and userspace
both report `620.73.04`. Vulkan enumerates the RTX 4090.

Three exact extracted-package runs used Wayland, fresh signed-out profiles and
13 GiB cgroups (`MemorySwapMax=0`):

- 0.61: menu and Vulkan startup passed, but zero client presentations for
  120 seconds; displayed image became black. Guarded dispatch alone is not
  the startup fix. No physical 0.61 install was performed.
- 0.56 control: first client present at 15.113 seconds, last sampled count 232;
  displayed Roblox menu verified and user confirmed it worked.
- 0.62: first client present at 18.393 seconds, last sampled count 255;
  displayed sign-in view verified. No GL/Vulkan trace files. Visible input
  differed, so these are not pixel-equivalence or gameplay-speed results.

The removed diagnostic dispatch also overrode GL/GLSL version queries. The
integer-dialect flag did not preserve them; raw PS4GL reports an experimental
subset. New explicit `client-gl-version-diagnostic` preserves the old query
replay independently of tracing. This is not GLES3 conformance. Native PS4
build, 23 targeted host tests and Python syntax checks passed.

Candidate: `build/version-replay-client-v1/Robdux-Version-Replay-0.62.pkg`,
524091392 bytes, SHA-256
`3f6157cdab12fb09c353280010dc14bddbca30d19b1fd3d4c50af4934f450d09`.
628 extracted payload files/SFO verified. Emulator evidence is under
`build/{guarded-061,control-056,version-062}-postreboot/`.
Exact 0.56 remains the rollback artifact listed below. Preserve savedata/cache.

Fresh console discovery verified ShellCore and Receiver identity/code before
new RPC setup. Closing 0.56 initially returned EAGAIN: older launch tickets
14 and 17 had been incorrectly labelled collected after pending responses.
Querying those known pending results returned final values; close then passed.
The local `launch-current-robdux.py` now polls only explicit EAGAIN responses
for its known ticket and records pending separately from collected.

0.62 FTP staging passed full readback. BGFT task 1245 accepted installation;
installed package readback and physical boot verification are in progress.
Do not interpret this line as physical acceptance. Relevant source changes
remain uncommitted alongside pre-existing work; do not broadly reset/commit.

## 2026-11-22: reboot handoff — visible 0.56 restored, guarded 0.61 held locally

### Physical PS4 state

- Console: `192.168.32.229`; FTP was reachable on port `2121`, debugger on
  `744`, Receiver title `RMTT00001`.
- The exact 0.56 package was restored, fully read back over FTP and matched:
  `build/phased-allocator-client-v1/Robdux-Phased-Allocator-0.56.pkg`,
  523960320 bytes,
  SHA-256 `5e853aa6682a8e579a69eace6ab6103246ba6a74086fc138bf579f4695c4cd10`.
- It launched as PID 122 in that boot and the fallback command was accepted.
  The user then confirmed the display was no longer black. This is physical
  proof of visible 0.56 output, not proof of acceptable speed or gameplay.
- Leave 0.56 installed. 0.61 has not been uploaded or installed. Savedata and
  the restored `/data/cordial-shader-cache` were not deleted.
- After the workstation reboot, do not reuse PID 122, tickets, mappings or a
  debugger session blindly. Rediscover the live console state and fingerprint
  the process/package before reads or writes.

### Black-screen result and fix direction

- Physical 0.58, 0.59 and 0.60 all stayed black at zero client presentations.
  0.60 used the unthrottled pre-presentation looper; moving the active shader
  cache aside did not alter the result. It completed 682 shader compiles and
  77 links, so neither looper throttling nor cache contents explain the black
  screen.
- Restoring byte-exact 0.56 restored visible output on the same console. The
  first matching regression is 0.57 removing the diagnostic GL dispatch.
- The diagnostic wrappers call `diagnostic_pending_guard()` before resource
  mutations. Raw dispatch can mutate/delete resources still owned by pending
  frame recording. New `client-gl-guarded-dispatch` reuses that ownership guard
  without opening the GL log. Compile/link use lightweight progress wrappers,
  not shader-object scans. GL API tracing, Vulkan command logging, frame
  profiling and framebuffer readback remain disabled.
- Design/evidence note: `ports/orbis/graphics/GUARDED_DISPATCH.md`.

### 0.61 local artifact — do not promote yet

- Package:
  `build/guarded-dispatch-client-v1/Robdux-Guarded-0.61.pkg`
- Size: 524025856 bytes
- SHA-256: `c0cd2a9d35a163a9ab61ca04523e4854ab57bc92289fd164c8988dfadbf1f451`
- Local extraction passed 627/627 payload files and SFO title `RBDX00002`.
- Native PS4 `client_probe` build passed. A targeted host suite passed 23/23:
  heap guards, both loopers, sync/pipeline/frame ownership, recording,
  textures, all cache/compiler paths and swapchain ownership.
- Physical boot remains untested. Do not install 0.61 until the emulator gate
  below passes; retain exact 0.56 as rollback.

### Workstation reboot blocker and first checks

The running system was internally mismatched:

- running kernel: `7.3.4-arch1-2`;
- installed kernel: `7.3.5.arch1-1`;
- loaded NVIDIA module: `620.70.06`;
- installed `nvidia-utils`: `620.73.04-1`.

`vulkaninfo --summary` therefore failed to enumerate a GPU. The first headless
shadPS4 attempt stopped before guest entry because Xvfb exposed no Vulkan
device. The Wayland retry also stopped before guest entry; its 12 GiB cgroup
then recorded a memcg OOM. There was no `cordial-client-probe.log`, so neither
run is evidence about guarded dispatch.

After reboot, first run:

```sh
uname -r
modinfo -F version nvidia
pacman -Q nvidia-utils
vulkaninfo --summary
```

Require a real GPU from `vulkaninfo` and matching NVIDIA kernel/userspace
versions before starting shadPS4. Use Wayland (`--visible`) and an actual
memory cgroup; inspect the captured run and kernel OOM history before retrying
if it freezes or exits. The runner now selects Wayland in visible mode and has
explicit production switches for integer compatibility and guarded dispatch.
Only after an emulator client run reaches guest startup/presentation should
0.61 be installed on the physical PS4 and compared against 0.56.

### Repository state

The Cordial worktree is intentionally dirty. Relevant modified files include
`gl_bridge.c/.h`, `client_probe.cpp`, `package-client.py`, `run-emulator.py`,
looper/heap guard work and the new guarded-dispatch document. There is also an
existing dirty `third_party/libjnivm` submodule and untracked `artifacts/`.
Do not reset or broadly commit them. Review and commit only the verified scope
after the post-reboot gate.

The separate reusable toolkit exists at `/home/nichlas/ps4-remote-devkit`.
Its root commit is `1a3234d` (`Extract reusable PS4 remote development
toolkit`), its worktree is clean, and 6 package/FTP, 15 debugger/guard and 4
native receiver tests pass. It has no Git remote yet; no external repository
was created or pushed.

## 2026-11-22: 0.52 staged locally with staged loading view and session shader cache

Option client-startup-progress keeps the menu's VideoOut screen alive and
animates its Apothic TECH mark while loading client, startup and asset
preparation run. The worker joins before Vulkan owns the display. The
same view then indicates graphics setup, shader processing, linking and
waiting for the first frame. Only the graphics owner may paint, on fresh
images before the client draws. A returning owner looper can pulse the
view, and a stalled owner leaves the last status visible. App-managed
loading after its own first draw remains the client's responsibility.
Legacy SPIR-V linking also runs on the existing background compiler.
Cold starts keep their synchronous compile/link result semantics.

Independent client-session-shader-cache adds a 32 MiB process-only cache
with full source, stage, compatibility mode and attribute binding checks.
It survives EGL/compiler recreation. The disk cache is still independent.
The host restart fixture checks both stages byte for byte and recorded
146.263 ms first pass versus 0.194 ms after compiler restart, no new
preprocesses, compiles or links. Six targeted compiler/cache tests pass.
That fixture is not a measured PS4 gameplay load time.

Final local package build/smart-loading-client-v1/Robdux-Smart-Loading-0.52.pkg
SHA256 baa961bc6fe22b3f1b459f197624f1f2a3cb7a28a9f7475ce23ffb4aad0021df,
524091392 bytes, 627 payload files extracted and verified. Both new
markers enabled, timer 0, no persistent disk cache changes. Exact extracted
package tested in isolated shadPS4, 13 GiB memory cap, network on with fresh
signed-out profile. Animated boot and shader phases visually confirmed.
First client present at 22.531 s from menu selection, comparable to the
23.705 s cold control, not a cold-start speedup claim. Final displayed
Sign In image pixel-identical to control. 682 initial compiles, no reported
failures, then 83 client presents. Native build passes. Emulator captures
and timing under build/smart-loading-emulator-final/. Not installed or
uploaded. Previous 0.51 console session left untouched. Game join and the
682-to-first-draw stall still need retesting on PS4.

## 2026-11-22: 0.51 physical join stops after shader compilation, before first game draw

User reached signed-in menu and selected a game. The current PS4 process
PID321 was left running. Full available lifecycle log shows game start,
a second successful Vulkan display initialization, then a second loaded
notification. Process-wide EGL presentations advanced from 30683 to 30689
at the transition and remained 30689 while main-loop polls kept rising.

Own Cordial state sampled read-only three times over 8.395 s, fingerprinted
against the exact 0.51 ELF: loading count 682, loading frames 682, loading
handoff false, compiler totals 1364 compiles, 1538 preprocesses and 87 links,
cache hits 0. Compiler worker inactive, no queued worker job. New graphics
context has zero draws and zero client presents. Both graphics slots are
idle without a failure flag and the GL error slot is zero. EGL backend,
owner, context and surface are present and the context is bound. The 682
label is the completed count in this recreated context. There is no evidence
that shader number 683 is outstanding. The confirmed stall is between
completed setup and the first game draw. Why it stops there is unresolved.

GL diagnostic log is older than the transition and the program-link log
cannot be read over FTP. Zero in the live GL error latch is only a snapshot,
not proof that no earlier error occurred. Preserve evidence locally:
build/remote-control/network-pid321/game-stall-{ftp,live,lifecycle,egl}.json.
No new package, restart, input or frame capture. Next diagnostic should
trace the second EGL lifecycle, render dispatch and first draw after join.

## 2026-11-21: shadPS4 cache A/B reaches the same Sign In menu

Used the exact 0.51 package in fresh signed-out profiles and a 13 GiB memory
limit. Host NVIDIA loader initially failed because 620.73.04 userspace did
not match the loaded 620.70.06 module. Extracted the matching local cached
package and selected its Vulkan ICD and libraries for the emulator process.
No changes to installed drivers or the physical PS4.

With cache disabled, exact 0.51 showed the light background, blue mark and
pointer before Sign In. The same scene was visible with warm cache. Both
logged guest eventfd ENOPROTOOPT92 on the native SO_NBIO option. The new
fallback applies F_SETFL only on native ENOPROTOOPT42. Other errors propagate.
On shadPS4 allocation then succeeds and the client reaches DNS. The isolated
old emulator profile also disabled networking, which rejects native DNS.
Enabled connectivity only in the test profiles and repeated the A/B with
the same rebuilt eboot and assets. Both reached the full signed-out menu.
Window images at +5, 15, 30 and 55 seconds after first client present all
match exactly (1280x720 RGB, zero differing pixels). Guest framebuffer
readback sometimes showed stale or striped frames, so it was not used
for the visual comparison. 20.802 s from fallback selection to first
observed present with cache off, 13.914 s warm. Shader compile counts
682 versus 12, 670 warm hits, no reported compile/link/write failures.
All 43 complete emulator cache pairs matched both stages byte for byte on
fresh host relinking with the recorded original texts, mode and bindings.
This is one valid A/B with shipped client asset data, not a PS4 timing claim.

Private evidence: build/cache-menu-ab-051-online/ (repro.py, metrics and
window images) and build/cache-menu-ab-051-gpu/ (exact-package cache and
initial measurements). Do not publish cache files or screenshots. Native
build and five targeted tests pass (eventfd, socketpairs, poll and both
cache tests). Warm startup on physical 0.51 with the working eventfd
path remains untested. Live signed-in PS4 was left alone.

## 2026-11-21: 0.51 physical timing after successful sign-in

Cache-off startup reached 228/682 shader calls at AppBridge elapsed 248895 ms.
The 120-sample startup observer ends at that point, so this is a lower bound
on shader phase duration, not a full startup time. The available observation
log first records a client present on heartbeat 165 after main loop start,
roughly 2 min 45 s by the one-second heartbeat. Phone approval had no synced
timestamp, so approval-to-sign-in latency cannot be isolated from this log.

Read-only sample of own Cordial counters in current title PID321 verified
against the exact 0.51 ELF: no change in presents (98) or draws (4701) across
30 seconds. The available log's input count was unchanged during the sample.
A nearby transition from input count 97 to 99 left presents at 98, while
main-loop polls continue. This is not a measured active-menu FPS value.
Detailed profiling is inactive (frame_profile null, 0 records) despite the
packaged marker. No CPU/GPU breakdown available. Leave signed-in state alone.
Private numeric samples: build/remote-control/network-pid318/performance-051.json
and build/remote-control/network-pid321/render-samples-051.json.

## 2026-11-21: hardware controls for local socket nonblocking setup

The installed 0.43 PID306 was closed deliberately for repeatable probe runs.
0.45 (BGFT1217, PID309, ticket29) used BSD FIOCLEX/FIONBIO. Guest socketpair
advanced beyond close-on-exec setup, then FIONBIO failed EACCES13 for both
socketpair and eventfd backing sockets. 0.47 (BGFT1219, PID312, ticket30)
used BSD socketpair creation flags. Both atomic socketpair calls failed native
43, translated to Android EPROTONOSUPPORT93. Both probes reached END and passed
LAN echo, immediate poll readiness, public TCP, DNS and HTTPS HEAD. Raw numeric
evidence is in build/remote-control/wake-ioctl-probe-045* and
wake-atomic-probe-047*. Their normal candidates were not installed.

0.49 tries the native SO_NBIO option used by the verified PS4 internet socket
path, with the existing FIOCLEX command for close-on-exec. Probe checks actual
flag readback, empty socket EAGAIN, one-byte exchange and eventfd wake/rearm.
Normal and opt-in builds pass. Host poll, socketpairs and event-counter tests
pass for all three variants. Installed 0.49 (BGFT1221, PID315, ticket31).
v8 reports pair_error=0 pair_ready=0 event_error=0 event_ready=1. Eventfd
poll readiness, initial value, EAGAIN when empty, rearm and second value
all passed. Socketpair creation succeeded but its combined flag/IO check
did not. The exact failing subcheck needs separate instrumentation.
Other network controls pass. Native evidence:
build/remote-control/wake-native-option-probe-049*. Probe exited normally.

0.51 includes the verified eventfd SO_NBIO and BSD descriptor flag route.
Keeps the prior guest socketpair implementation pending a complete test.
Normal PS4 build and three targeted host tests pass. Cache remains disabled
for the stable menu.
Package: build/wake-eventfd-client-v1/Robdux-Eventfd-Fix-0.51.pkg
SHA256 821cbef8bf423eb748efd231d18ab1233f26df12b08ebf55a8ce01da15cbe13e,
523960320 bytes. Full staged and installed readback SHA256 verified (BGFT1223,
local slot released), and backed-up config files matched. PID318 launched,
ticket32 pending, journal build/remote-control/29aa4f666bbe4947af409a0d92f81c38.json.
Fallback selected. Timer 0, cache off. Cold shader phase finished with all 682
calls and no errors. User confirmed Quick Sign In displayed the code, phone
approval completed and the account signed in after a slow transition.
PID318 numeric trace at 22:17:04 UTC shows three successful guest eventfd
creations, guest DNS success, a public TCP connection on port 443 with
SO_ERROR=0 and positive sends/receives. Numeric evidence:
build/remote-control/network-pid318/. Leave the signed-in run open.
No measured approval-to-home duration, screenshot or authentication data.
Exact 0.51 artifact above is the first confirmed sign-in candidate.
Shader-cache menu regression and post-approval latency remain separate work.

## 2026-11-21: PS4 wake probe reproduces local descriptor failures

Physical diagnostic 0.44 installed and FTP-hash verified (BGFT1213, slot
released). Package build/wake-probe-package-v1/Robdux-Network-Test-0.44.pkg,
SHA256 2f78f2736cd028f82537a06ba2f0e2a8259b5ba62affd610eff84bfb1f4c2444,
524025856 bytes. PID300 closed deliberately, ticket26 collected. Probe PID303,
ticket27, launch journal 25114dfe0bf74d63a5ce39adda0884c9.json. Probe reached
END. Actual guest socketpair(AF_UNIX, SOCK_STREAM|NONBLOCK|CLOEXEC) returns
EINVAL22; the exact failing step inside that provider remains uninstrumented.
Guest eventfd(1, NONBLOCK|CLOEXEC) returns EACCES13 and never becomes readable.
Its backing socketpair creation succeeds and F_SETFL(O_NONBLOCK) fails with
native EACCES13. Do not bypass that failure while leaving the sockets blocking.

Both fixed-byte LAN echoes pass, both zero-time readiness batches are 16/16,
Android public TCP connect reaches write readiness and SO_ERROR=0, DNS succeeds
and certificate-checked SceHttp HEAD completes (HTTP404). Thus there are two
reproducible local Android provider failures despite public network access in
the probe. Causal link to Quick Sign In remains to be measured in the client.
Private evidence: build/remote-control/wake-probe-044.log and
wake-probe-044-network-metadata.log. Exact 0.43 restored, full installed SHA256
verified (BGFT1215, slot released). Probe ended and ticket27 collected. Launched
PID306, ticket28, journal 444236cc28924a638cb9730e9ed43340.json, fallback
selected. Cache marker remains disabled and saved. Cold startup in progress.

## 2026-11-21: Warm 0.42 menu regression and loading-frame ownership fix

Physical 0.42 PID291 used 670 hits and only 12 Vulkan compiles for 682 shader
calls. All 45 recorded program links succeeded. User saw a small blue element
and pointer where the menu should be. Client frame count continued advancing.
The sole connect was TCP to a private IPv4 destination on port 5052, matching
the separate development websocket described in docs/NEXT.md. No auth traffic
was identified. Quick Sign In remains unresolved.

PID291 closed normally. Renamed only the cache enable marker to
/data/cordial-shader-cache-enabled.warm291-control, preserving cache contents.
Same 0.42 launched cache-off as PID294, ticket24, journal
build/remote-control/2f031b2d169d4c37ae935ce821d6c5cd.json. First 88 shaders
compiled with zero cache hits/writes or errors. Reached at least 194 shaders
before closing the control to retry the upload. No cache-off menu result.
Marker restored and verified before launching 0.43.

The loading view had a stop flag with no setter. It could clear and drain an
already recording or retained client image. The bridge now draws loading only
on a fresh image and latches the handoff when client frame recording begins.
The fresh-process shader test now checks cold/warm byte equality for compiled
and linked SPIR-V. Six host tests and the PS4 build pass. Candidate 0.43:
build/loading-fix-client-v1/Robdux-Loading-Fix-0.43.pkg (523960320 bytes), SHA256
5b9bf2802d34174c49f933b2894eee927ee885670c0ba2fe7b8eb772de38b171.
All 625 payload files extracted and verified. First upload interrupted and its
partial prefix mismatched. Fresh upload and complete installed FTP hash pass.
BGFT1211 completed and slot released. PID297 launched at 20:49:14 UTC,
ticket25, journal build/remote-control/dbc35d2b31fb41c79ed4707762ae2f3e.json.
Menu fallback selected, timer 0, cache enabled. PID297 has 682 shader calls,
678 hits and four compiles with zero shader or cache write errors. Hardware
logs LOADING_DONE at 198 loading frames, followed by advancing client presents.
User reports a white display with warm cache on 0.43 despite the handoff.
PID297 reached 31 client presents and was closed deliberately for the control.
Same installed 0.43 now running cache-off as PID300, ticket26, journal
build/remote-control/b2b93d73a5be4adbb1684baab32e9420.json. The enable marker
is preserved at /data/cordial-shader-cache-enabled.white297-control. Cache
files and loading-view setting remain in place. Control journal:
build/remote-control/cache-control-043.json. Cold control completed 682 fresh
compiles with zero hits, zero writes and zero compile/link errors reported.
LOADING_DONE at 682 loading frames, then client presents observed. Leave PID300
running with cache disabled. User confirmed the menu returns and Quick Sign In
still shows no code. At 21:19:10 UTC PID300 frames advanced (107 to 110) and
input count was 34. The only recorded connect was private TCP/5052. No guest
DNS, public connect or data transfer was recorded in the bounded trace.
The login issue reproduces independently of the menu symptom. Do not infer
console internet failure from this client trace. Leave this run available.

Built a follow-up probe using actual Android socketpair and eventfd providers.
It checks poll readiness and the initial eventfd value, and records native
fcntl setup failures and guest socketpair/eventfd/pthread creation errors.
No behavior changes. Normal and opt-in native builds plus android_poll,
android_socketpairs and android_event_counter pass. The opt-in boot files are
private at build/quick-sign-in-wake-probe/ and hardware results are still pending.

## 2026-11-21: 0.40 Quick Sign In still has no code; readiness probe passes

User confirms Quick Sign In spins without QR/code in PID285. Read-only numeric
FTP diagnostics show all 682 shader calls completed, 1364 cache writes and no
compile/link/write errors; main-loop presentations advance (247 at 20:07:35 UTC).
No send/recv or DNS call is recorded; one nonblocking connect only. Reading
only our verified 0.40 Cordial counters via debugger confirms 33441 completed
poll calls, so the first 16 logged timeouts are not the whole run. No injection,
engine-memory inspection, screenshot, auth code or session read was performed.
Own message-waiter metadata samples were empty/transient, not a useful result.

Prepared diagnostic 0.41 tests native/Android poll with timeout zero on already
connected sockets, plus actual Android socket/connect/poll to the public test
address. It does not load Roblox. Numeric trace now separates later readiness
and errors from early idle calls, and records requested poll masks/timeouts,
socket family/type, destination port and coarse address category (not address).
ASan/UBSan native network/resolver and rebuilt android_poll host tests pass;
native diagnostic build passes. Package extraction verifies all 627 files:
build/network-compare-package-v12/Robdux-Network-Test-0.41.pkg
SHA256 27fff39f2f8a11c56ae2f601a905d393f67f348fcce3cbf762497cb152fc17ca,
524025856 bytes; matching ELF beside it. Installed/FTP hash verified, BGFT1207,
local slot released. PID285 closed normally, Receiver resumed, ticket21 collected.
Probe launched PID288 at 20:18:55 UTC; journal91e4ad47ee7147048ec7f7207ad02f29,
ticket22 pending until Receiver awake. Both LAN echoes match; native and Android
zero-time polls each report 16/16 readiness with zero errors on both LAN/WAN.
Actual Android open/connect/poll also passes: EINPROGRESS115, ready1/events4,
SO_ERROR0. DNS and certificate-checked SceHttp HEAD pass (HTTP404), then END.
This rules out the zero-time readiness hypothesis; authentication is untested.
Private fixed-byte echo service completed and closed. Evidence:
build/remote-control/network-native-v5.log.

Prepared normal 0.42 with the same cache identity as 0.40 and more bounded
numeric traces (including readv/writev). Normal build and ASan/UBSan tests pass:
build/network-trace-client-v1/Robdux-Network-Trace-0.42.pkg
SHA256 188acfa1ec6120edfd4ba9251e2e079edc23c0d1fa006e640b7ff60745d70653,
523960320 bytes. Staged upload timed out once; verified the 308543120-byte prefix,
resumed it, then verified the complete readback before rename. Full installed
FTP hash and backed-up configs verified; BGFT1209 complete, local slot released.
Probe PID288 exited, Receiver resumed, ticket22 collected. Normal 0.42 launched
at 20:25:19 UTC as PID291, journal e73a30f575d844958ac240bf3686c8c8.json,
ticket23 pending while worker suspended. Credentials restored; menu ready then
fallback selected. Timer 0, diagnostic marker absent. Leave this run open.
Initial network trace shows UDP socket capability probes for IPv6 and IPv4;
actual connection/cache activity not reached at 20:26 UTC. Next inspect real
client socket type/port/category/poll interest and measure cache reuse. This is
diagnostic instrumentation, not another claimed networking fix. No screenshots
or authentication data. Evidence: installed-network-trace-v1.json and
build/remote-control/network-pid291/.

## 2026-11-21: wake-pipe EINVAL isolated; combined 0.40 installed and starting

User explicitly authorized fixing networking, building with the cache fix and
trying again. Closed PID279 normally, resumed Receiver and collected old
ticket19. Diagnostic 0.39 installed/FTP-hash-verified as BGFT1203, slot released,
then launched PID282, ticket20, journal1cafe2dea29a444bbb9e252a338dc570.json.
This probe skips Roblox and reaches END; both fixed-byte LAN echoes pass,
native readiness/DNS/TLS HEAD pass, while actual Android poll fails EINVAL.
Trace proves the failure at internal pipe F_SETFD(FD_CLOEXEC); pipe creation,
GETFL and SETFL all succeed. A separate verified ShellCore pipe test passed and
was not used as proof of app compatibility. Evidence saved privately:
build/remote-control/network-native-v4.log and network-native-v4-metadata.log.

Fix: shared create_wake_pipe omits unnecessary CLOEXEC only for private Orbis
wake pipes (no fork/exec provider); Linux still sets it. Never fake success for
guest fcntl. Used by message waiters, event-counter waiters and pipe loopers.
Failure cleanup/errno preserved. Added actual guest-poll probe and bounded step
metadata. Six host tests and normal PS4 build pass. Complete shader cache from
c375c9bb is included unchanged; new format needs its first cache fill.

Candidate normal 0.40, local extraction verifies all 625 payload files:
build/network-cache-client-v1/Robdux-Network-Cache-0.40.pkg
SHA256 a8b1b531392d19fd82341cfec6fe27afd08a026fb7717c24250d2c4eb4e67b96,
523960320 bytes. Matching client_probe.elf retained beside package. Diagnostic
option OFF, no diagnostic marker, observation timer 0. Full staged and installed
FTP SHA256 verified; two accessible config backups unchanged, private session
directories left untouched. BGFT1205 completed and local worker slot released.
Diagnostic PID282 had exited normally; resumed Receiver and collected ticket20.
Normal 0.40 launched at 19:43:50 UTC as PID285, journal
build/remote-control/2216d4fb8b3b442c873528b83f73460a.json, ticket21 uncollected
while Receiver is suspended. Credentials restored; menu ready then fallback
selected. Initial startup passed JNI_OnLoad, CA installation and Activity Surface
delivery; no authentication claim yet. Leave this normal run open. Evidence:
build/remote-control/installed-network-cache-v1.json and network-pid285/.
Physical 0.40 trace at 19:50:46 UTC confirms wake_pipe, GETFL and SETFL succeed,
and guest poll now reaches native readiness and returns 0 without EINVAL. The
bounded first 16 returns are timeouts; this does NOT prove connection completion
or authentication. No send/recv or named DNS result observed yet. Shader progress
is 253 completed calls, 506 cache writes, zero write/compile/link errors and no
hits (first fill of the new cache format). Loading frames advance to 253; engine
observation/main UI has not started. A transient FTP connect timeout recovered;
no console restart or new app close was sent. Keep this normal run open for the
user's Quick Sign In attempt. Preserve exact 0.37/0.38 and diagnostic artifacts.
Next observe data I/O and full cold/warm startup; physical warm timing remains
pending. No auth code/screenshot capture; user handles Quick Sign In.

## 2026-11-21: complete shader cache candidate prepared; keep user's run open

User restarted after 0.37 unexpectedly exited, then reported very slow shaders
on every start. No observation timer: actual PID276 log says duration_ms=0;
no close was sent to PID276. It disappeared around the last log write 19:05:46
UTC; sce_coredumps was empty. Cause remains unknown. Its native trace did expose
socket SO_ERROR=0 but guest_poll returning -1/guest errno22, before any native
poll-enter marker. This is a separate networking lead, not a proven crash cause.

Current user-started process is PID279, RBDX00002 / installed 0.37. It was left
untouched: no close, installation, input or capture. Last shader observation in
this turn was 405 completed calls, zero reported failures. Receiver PID215 and
worker216 remain from the same boot; ticket19 is still uncollected. Recheck all
live identities and state before a future remote operation.

Cache gaps found in source: cache lookup was after costly legacy preprocess and
validation; legacy pair linking had no cache; identity included __DATE__/__TIME__.
Fixed original-source compile caching and complete pair caching (both sources,
ordered bindings and compatibility mode), with full input/checksum validation.
Compiler libraries and translation-source SHA256s now determine identity.
Moved legacy preprocess/translation into the existing compiler worker along with
SPIR-V compilation; cold pair linking still runs on the owner. Numeric
SHADER_CACHE counters expose hits/misses/writes/write_errors and actual work.
Direct-mapped slots still collide/evict (2048 per namespace); inputs >64KiB do
not cache. The new format needs one initial cache fill, not every restart.

Five targeted host tests pass: low-level cache/corruption, worker ownership,
fresh-process complete cache, reused compiler and background compiler. Fresh
process fixture: 122.839ms cold / 0.329ms warm; warm has zero preprocesses,
compiles or links. Binding/mode changes and invalid sources tested. These are
host fixture measurements, not physical PS4 startup timings. Native build passes.

Prepared locally only, NOT installed or uploaded:
build/shader-cache-client-v1/Robdux-Shader-Cache-0.38.pkg
SHA256 ee6b3502a525fc16ba067f46a3e451c6680a22a4fe0c9cea72ca31de11f4cc23,
523960320 bytes; all 625 files extracted/hash-verified. Timer remains zero and
full MRT stage preserved. Do not replace the user's active test without first
coordinating the next run. Physical cold/warm 0.38 measurement remains pending.

## 2026-11-21: 0.36 Sign In confirmed; Quick Sign In still has no code

Physical PID273 reached Sign In, confirmed by the one requested startup frame
(18:33:43 UTC). The earlier suggestion that startup had hung was premature:
682 shaders completed with no compile/link errors and presents later advanced.
User opened Quick Sign In and reports neither QR nor code. No captures were
requested or read after they started authentication.

The native trace contains three socket creations and one EINPROGRESS connect,
with successful option/name queries, but no traced DNS completion or data I/O.
This does NOT prove what stopped the authentication request. Looper timeouts
are idle-poll counters, not evidence of HTTP timeouts. No heap-guard errors.
FTP and verified ShellCore read-only open both deny the private player log
directory (EACCES); no directory permissions or session contents were changed.

Added bounded numeric entry/result traces around guest DNS/select/poll, native
DNS parsing/results, fcntl, poll, and SO_ERROR value. No names, addresses, URLs,
response bodies or auth codes are logged. This is diagnostic instrumentation,
not a claimed networking fix. Native build and ASan/UBSan network/resolver
contracts pass; rebuilt host android_poll and android_addrinfo tests both pass.
The Linux MCP cannot observe these physical PS4 providers.

Candidate 0.37: build/native-network-client-v2/Robdux-Native-Network-0.37.pkg
SHA256 99ac19ec17c4d0a3ad9983839cdb55512fbdf110512916ab96e8f6f5606de5d2,
523894784 bytes; all 625 packaged files verified. Based on the complete MRT
stage, timer remains zero. Full staged and installed FTP hash verified; BGFT1201
completed and its worker slot released. Exact 0.36 is retained as rollback.
PID273 closed normally; launch ticket18 collected after Receiver resume.

0.37 launched at 18:49:29 UTC as PID276, journal
build/remote-control/dba693351a8f4c14aba708ec36e918f1.json, ticket19 still
uncollected while Receiver is suspended. Credentials restored, helgmenu ready
verified, then fallback selected. Leave this run open. Initial PID276 trace
shows socket creation and guest select entry/timeout; no authentication claim
is justified. Wait for slow startup, then user must retry Quick Sign In.
No screenshot is queued. Only print PID276 numeric network lines, not raw
player logs or auth fields. 0.37 instrumentation is committed at 7e409275;
current app has not yet reached a verified Sign In image in this run.

## 2026-11-21: native socket/resolver integration, normal-client boot underway

User explicitly requested implementing the native-network fix, then asked to be
notified once Sign In is visible before switching the TV input. They will try
Quick Sign In themselves; do not read or output the code or credentials.

Implemented PS4-only libc boundary in runtime/native_network.c and
native_resolver.c, linked through cordial_loader_io. Native sockets use sceNet
for creation, connect, options, I/O and readiness; ordinary fds remain libc.
Mixed poll includes pipes/files with a bounded 10ms sampling interval. Fd flags
are tracked for owned sockets and kqueues; close clears ownership. Existing
guest dup/exec support is absent, so unsupported socket fcntl duplication is
rejected rather than producing an untracked alias. Native DNS uses the verified
3-second sceNet resolver and preserves owned addrinfo/hostent contracts;
numeric address parsing remains in the SDK. Named lookup currently returns
IPv4, not synthesized IPv6. Linux runtime selection is unchanged.

Physical staged results (all diagnostics reached END):
- 0.33 / BGFT1193 / PID264: fixed socket nonblocking, connect, LAN echo, public
  TCP and mixed socket/pipe poll. SDK DNS still failed ENOTSUP, epoll CLOEXEC
  creation failed EINVAL.
- 0.34 / BGFT1195 / PID267: native DNS now succeeds through getaddrinfo. Raw
  kqueue and plain epoll create work; kernel fcntl on kqueue fails EINVAL.
- 0.35 / BGFT1197 / PID270: tracked kqueue flags fix epoll create. Socket fstat
  succeeds. epoll_ctl and epoll_wait return writable with exact opaque data
  0x1234 for LAN and WAN; mixed poll returns both socket/pipe readiness. Both
  paths pass LAN echo, DNS succeeds, and HTTPS HEAD returns 404 with default
  TLS validation. This does not prove BoringSSL login or gameplay.
Private evidence: build/remote-control/network-native-v{1,2,3}.log and journals.

Validation: 12 existing host network/fd/epoll/stdio tests pass. New host contract
tests pass with AddressSanitizer and UndefinedBehaviorSanitizer, including
allocation failures, list/sublist ownership, resolver timeouts, hostent bounds,
fd reuse, queue flags, duplicate poll entries and mixed poll. Run
python3 ports/orbis/runtime/test-native-network.py --sanitize (SDK headers only;
sceNet calls are mocks on host). Native and normal builds pass.

Normal candidate installed with full FTP hash verification (BGFT1199):
build/native-network-client-v1/Robdux-Native-Network-0.36.pkg
SHA256 0b34f40feb53aa66de107115a604e4270d77e0c5402e0fc5f69b70866ef382cf.
The complete baseline stage is preserved, with new eboot and version/title;
no diagnostic marker and client-observation-seconds=0. Diagnostic option is OFF.
Added bounded /data/cordial-native-network.log (only operations, results and
byte counts, no URLs, names, bodies or tokens). A near-complete FTP upload timed
out; its prefix and full resumed file were verified before installation.
Installation slot1199 was released before launch. Normal client PID273 started
and selected the embedded client through the menu. Shader compilation is
advancing without errors or heap-guard entries; Sign In has NOT been observed
yet. Keep the application running for the user's requested test. Launch ticket18
(journal52e2f6a395664e4b892713726c8b89a5.json) remains uncollected while Receiver
is suspended. Native test PID270 exited and ticket17 was collected. Evidence:
build/remote-control/native-client-live/observations.jsonl. One startup frame
request was queued; stop captures before the user enters Quick Sign In so no
code/credential is read. Previous exact MRT package remains for rollback.

## 2026-11-21: physical network failure isolated against UT99

The user authorized closing the running login session and testing physical
networking against UT99's native backend. The full-stage diagnostic 0.31
(SHA256 d358a0140952a5c74b53d27dcb59b3bf5554e82103a8f0042c9ad4740fa3146d,
BGFT 1187, PID 258) ran to END and produced:

- POSIX socket() succeeds, but F_SETFL(O_NONBLOCK) fails with errno 13 (EACCES)
  for both LAN and public WAN targets. No POSIX connect was attempted afterward.
- sceNet nonblocking succeeds; LAN fixed 16-byte echo matches, and TCP to a
  resolved auth.roblox.com address on port 443 reaches writable/SO_ERROR=0.
- POSIX getaddrinfo(auth.roblox.com) returns EAI_SYSTEM (-11), errno 13.
- Initial native DNS EINVAL is NOT valid failure evidence: that test mistakenly
  supplied 2 microseconds. UT99 uses 3000000; the revised test corrects it.

Evidence: build/remote-control/network-result-v6.log, installation and launch
journals. This identifies a real POSIX compatibility failure on physical PS4,
not yet a verified fix for Roblox authentication. No engine/network backend was
changed. No account data, cookies, passwords, or Quick Sign In codes were read.
The prior instruction below to leave PID 243 running is superseded by the user's
explicit permission to close it. Receiver task 1175 was released before testing.

The corrected 0.32 diagnostic (SHA256
bab34cc98856113946f629481aa4ed7bc73b92f46e12cf16a23fbb482aabc1a6,
BGFT 1189, PID 261) reached END. It reproduced both POSIX EACCES failures and
both native TCP successes. Native DNS with a 3000000us timeout succeeded;
SceSsl/SceHttp HEAD https://auth.roblox.com/ succeeded with HTTP 404 and default
certificate verification intact. This is a public root-path response, not a
login/Quick Sign In API success. Evidence: network-result-v7.log in the same
private directory. No new coredump or crash claim is made for failed mini-package
starts. The timeout-interrupted upload was resumed only after a matching prefix
hash, then full-file hash verified before installation.

Next implementation: replace the physical POSIX socket/resolver boundary using
UT99's sceNet contracts. Cover nonblocking flags, SO_ERROR, errno conversion,
close/dup ownership and poll/epoll integration together; fixing DNS alone leaves
fcntl(EACCES). Keep Linux behavior unchanged. Test numeric LAN echo, public TCP,
DNS and TLS again before asking for a user login test. Native SceHttp succeeding
does not itself validate the client's BoringSSL path or authentication.

`CORDIAL_NETWORK_PROBE` is opt-in; both enabled and disabled native builds pass.
The working local build cache is restored to OFF. See
ports/orbis/NETWORK_COMPARE.md for the diagnostic boundary and packaging caveat.

After diagnosis, the exact prior MRT package was restored as RBDX00002
(BGFT 1191) and the complete installed file was read back and matched SHA256
cecf21df0563818ddaeaaf70286e1fe480a83e291acaa3636ea6afd003532817.
Accessible backed-up configuration files were verified unchanged; no data or
shader-cache directories were deleted. See installed-restored-mrt.json and the
restore journal in build/remote-control. The diagnostic has exited, temporary
LAN listeners have expired, and Receiver is active. The restored app is not
running and its display version is still 00.25. Authentication remains unfixed.

## 2026-11-21: MRT package installed on physical PS4

At the user's request, the exact emulator-tested package from
`build/mrt-client-package-v3/Robdux-Helgtest-0.25.pkg` was uploaded with full FTP
readback, installed as RBDX00002 (BGFT task 1173), and verified by full SHA256
readback of `/user/app/RBDX00002/app.pkg`:
`cecf21df0563818ddaeaaf70286e1fe480a83e291acaa3636ea6afd003532817`.
This is the MRT implementation committed as `353bea4d`; its display version is
still 00.25, so the version label alone cannot identify the new build.
The prior hardware package remains local in `build/weekend-025` for rollback.
Existing accessible configuration files were backed up and verified unchanged;
private activity/session directories were not readable and were not deleted.

The new process (PID 240 in this console session) reached the weekend menu and
selected the embedded client. Cache, worker and loading-progress markers were
enabled. No client shader compiles or presentations were recorded before exit.
The user explicitly confirmed closing the application because no progress bar
was visible. This was NOT an observed crash; the empty coredump directory and
process exit must not be presented as crash evidence. Physical rendering and
loading-progress acceptance remain pending. No test process was left running.
Launch ticket 7 was collected after resuming the verified Receiver. The user
then confirmed accidentally uninstalling the application because of its old
version label. The exact same MRT package was reinstalled (BGFT task 1175),
and full installed-file SHA256 was verified again. See
`build/remote-control/reinstalled-mrt-verification.json`. The user launched the application after reinstall (PID 243 in this session).
Physical progress-bar and Sign In screen visibility are now user-confirmed.
All 682 client shaders compile successfully, including shader 65609; the latest
collected logs show 42 successful links, zero link failures, no heap-guard
entries, and presentations advancing from 1 to 21. Cache files are written.
Cold startup is very slow and initially black before shader work starts.
The SHADER_WORKER started log line is absent despite its marker being present;
background-thread activation on hardware remains unverified.
The controller reports direct=0: left stick/D-pad move the pointer, Cross clicks,
Circle goes back. The user is testing sign-in; leave the running app alone.
The local Receiver installation slot for task 1175 was NOT released: its health
request timed out because the user had already started Robdux. No reset write
was sent. Release it only after Receiver resumes and its completed task is
verified. Latest evidence: build/remote-control/mrt-reinstall-live/.
All sessions must be revalidated after a console restart.

## 2026-11-21: actual four-target MRT rendering

Implemented MRT through shader translation, native exports, framebuffer state,
render passes, blending, clears, read selection and colour blits. The GPU test
found and fixed two additional native defects: ACO exported MRT0 only, and GNM
used a byte stride of one instead of four for blend registers. Donor checkouts
remain untouched; private archive copies have pinned input hashes.

All 110 host tests and the full native GPU suite pass. The real client performs
682 shader compiles with zero failures, including the previously rejected
5735-byte fragment shader 65609. The synchronous capture shows a complete
login screen followed by background-only frames, so the separate disappearing
UI problem remains open. See [MRT.md](ports/orbis/graphics/MRT.md) for exact
controls, limitations, logs and the local package hash. Physical PS4 validation
is pending and the previously hardware-tested 0.25 package is unchanged.

## 2026-11-21: shader cache and background compiler experiment

The weekend launcher, console startup/heap diagnostics, unlimited interactive
observation and initial shader-cache/progress prototype are committed and pushed
as `55ee3feb`. The physical 0.25 package was left untouched during this work.
Compiler experiments below run only in isolated shadPS4 profiles.

The current prototype has an opt-in native compiler worker and a dark loading
panel with a blue activity bar and actual completed shader count. Validation
and cache I/O run on the worker; the graphics owner pumps the view while waiting
for the real result. GL compile calls retain synchronous result semantics and
linking remains on the owner. Cache entries compare exact translated source,
stage, compiler-library fingerprint and translation-unit build stamp. Failed or
corrupt entries compile normally. Markers, controls and validation are in
[GL_DIAGNOSTICS.md](ports/orbis/graphics/GL_DIAGNOSTICS.md).

All 109 host tests passed; the additional direct-map collision test also passed.
The local emulator package is `build/shader-worker-package-v2`, SHA256
`1204444044b7f2c9812f3ae7152ecf7841b31e77bf75b9b0bf304c2d5460f0a1`.
Package extraction verified all 625 files. This package is not installed on the
physical console. Private cache sources, profiles, packages and captures stay
under ignored `build/`; do not commit them. The earlier `build/shader-cache-cold-3`
harness attempt started before package extraction completed and failed before
client launch; subsequent fresh-profile runs used verified packages.

Final worker cold/warm/warm test-sequence times were 49.579/42.623/40.095 seconds;
the same-package synchronous cold control took 42.491 seconds. These include
menu checks and observation, not just loading. The worker keeps progress moving
but currently adds cold-start overhead. All four reached client presentations.
The warm1 capture shows the complete login UI. Longer worker and synchronous
control runs also captured frames with only the background; the synchronous
control alternated from complete UI to background-only within three seconds.
Visual stability is still open and must not be inferred from present counts.
There is also one preexisting rejected fragment shader at output location 1 in
baseline and both modes; no failed links were observed. See the diagnostics
document for exact private evidence paths. No shader work is left running.

## Horse Trials keyboard playtest in shadPS4

The user played Horse Trials on the PC with the direct keyboard controls and reported it playable. The Horse Trials launcher enables movement and camera input alongside the menu pointer. The Swedish controls and launch command are in [TANGENTER.md](TANGENTER.md). In a separate isolated shadPS4 run, `run-a5m9flli`, the client received movement presses and releases, including diagonal movement, interaction, jump and camera transitions. The emulator exited zero. The direct-input eboot SHA256 is `13a93af7dec6cc4c3ffe2f212c548b7b570ad5b17809490e1fdb2ce4dc184c00`. The timing measurements below used the preceding graphics build. Physical PS4 validation is pending.

## 2026-11-18 Horse Trials GPU uploads and frame pacing

The default `ports/orbis/play-input.sh --horse-trials` profile now combines capacity-aware GPU vertex buffer reuse, a two-way index-bounds cache, five graphics policy polls per second and frame-interval-only reporting. Add `--client-frame-profile` for full graphics diagnostics. The new markers are local to the run. To reproduce the previous configuration in a control-enabled run, remove `cordial-gpu-packed-fit`, `cordial-index-range-cache`, `cordial-batch-policy-poll` and `cordial-frame-times-only` from its isolated guest data directory. The prior eboot is retained in `build/orbis-loader-opt/emulator-runs/run-tdmtcxq1/client_probe/eboot.bin`.

Run `run-rd2ky4dt` compared four configurations in one live Horse Trials session, twice each in mirrored order. Each observation followed 15 seconds of warm-up and used four W/D/S/A circuits. Measurements are individual guest presentation intervals. The courtyard and avatar were confirmed in the captured game frame. Online scene complexity varied from 391 to 399 issued draws/frame.

| Geometry and configuration polling | Graphics diagnostics | Frames | FPS | P95 ms | P99 ms | Frames over 33.33 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Previous | Full | 1380 | 29.32 | 39.25 | 46.23 | 53.55% |
| New | Full | 1620 | 33.62 | 35.96 | 44.98 | 11.54% |
| Previous | Intervals only | 1530 | 32.04 | 35.94 | 43.85 | 14.77% |
| New | Intervals only | 1680 | 35.18 | 34.97 | 40.69 | 8.99% |

The new full-profile run skipped approximately 830,000 index examinations per frame and scanned 207,450. All four configurations recorded zero packed GPU fallbacks. The 33.33 ms P95 goal remains open. The summary is in `build/frameplay-summary.jsonl`. All 105 host tests passed and the PS4-targeted index invalidation and pixel readback fixture passed in shadPS4 run `run-_mim76fd`. The tested client eboot SHA256 is `19d68405bdd4b19a8b0ccd0ca364d38527ec39f12738f4427b850faf83babb53`. The interactive launcher smoke test used a 40-second observation in run `run-y5ad4od8`. All four new settings, pipelining and deferred flip were active in the guest frame report. Pad mode was requested, the guest completed teardown and shadPS4 exited zero. Physical-console performance and physical pad feel are pending.

In shadPS4 run `run-55cz5oh7`, allowing a retired Vulkan vertex buffer to hold a smaller payload within its original buffer capacity improved the paired moving result from 27.41 to 28.09 FPS and P95 from 45.68 to 42.30 ms. Only 0.15 out of 9.06 uploads per frame repeated the same CPU cache ID. Comparing the old bytes before invalidating a CPU entry reduced uploads but increased P95 to 46.62 ms with capacity reuse enabled. That comparison was removed.

Run `run-xy10ghhi` reduced copied vertex bytes from 918 to 557 kB/frame by skipping unused prefixes. FPS went from 28.93 to 28.45. Caching only the most recent index range on each buffer avoided approximately 1% of index scanning. The following four movement windows held the geometry settings fixed. Checking live graphics configuration files at 5 Hz improved 27.49 to 30.94 FPS and P95 from 40.87 to 37.72 ms. Each variant was sampled twice in mirrored order. See `build/gpucompare-summary.jsonl`, `build/indexsuffix-summary.jsonl` and `build/policybatch-summary.jsonl` for measurements.

## 2026-11-18: Horse Trials moving from 25.85 to 29.00 FPS in shadPS4

The emulator launcher now accepts `ports/orbis/play-input.sh --horse-trials`. It selects the optimized client, API 33 and the tested graphics settings, including a 96 MiB CPU vertex cache and page-capacity reuse. It stages the settings in the new emulator profile. The bounded interactive run defaults to 15 minutes. On this workstation the benchmark used a 13 GiB systemd memory limit. The launcher accepts the existing observation and timeout overrides.

The CPU allocator already maps bulk data in 16 KiB pages. Adjacent logical sizes now optionally share idle storage when they fit the same mapping, including its allocator header. Cache keys and GPU uploads retain the exact vertex count. The shared live and idle CPU budget charges full retained capacity. New frame timing fields record individual guest presentation intervals in continuous 30-frame windows. Four size counters track fresh allocations by requested payload (upper limits 128 KiB, 512 KiB, 2 MiB, then larger).

Final run `run-tdmtcxq1` measured eight movement windows in one online session in order A/B/C/D/D/C/B/A, with 15 seconds of warm-up and four 1.5-second W/D/S/A circuits per window. The first partial timing row was excluded. Both observations for each policy are pooled below. P95 and P99 are individual presentation intervals, and FPS is total frames divided by their total elapsed time. The live scene varied from 407.5 to 411.8 draw calls per frame across configurations.

| CPU cache | Frames | FPS | P95 ms | P99 ms | Frames over 50 ms | Fresh allocations/frame | Pack ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| A: 64 MiB, exact size | 1230 | 25.85 | 44.78 | 54.50 | 1.95% | 8.38 | 9.290 |
| B: 96 MiB, exact size | 1320 | 27.60 | 42.35 | 50.30 | 1.14% | 4.52 | 6.959 |
| C: 96 MiB, page capacity | 1380 | 29.00 | 39.46 | 48.27 | 0.72% | 1.59 | 6.325 |
| D: 64 MiB, page capacity | 1260 | 27.31 | 40.63 | 45.77 | 0.48% | 6.38 | 8.541 |

The launcher selects C for the highest measured throughput and lowest P95. D had the lowest P99 in this series. C peaked at 79.69 MiB of charged CPU payload and recorded zero GPU fallbacks. The existing experimental texture-retirement filter was fixed across all configurations. Graphics settings also match across windows except for the two CPU markers. Camera and avatar pose can drift between circuits. These results apply to this emulator scene.

Earlier control runs: `run-lbydhfzh` measured 26.60 / 26.66 FPS for 64 / 96 MiB exact-size recycling, with 8.42 / 4.33 fresh allocations per frame. In the stationary control both budgets reached zero fresh allocations. `run-esel_kon` measured 28.63 / 29.57 FPS for the same two configurations. At 96 MiB the 512-entry cache hit its slot limit under movement. Increasing to 1,024 slots instead hit the byte limit and slowed the scene to 26.66 FPS. The final implementation retains 512 slots.

Reproduce with the graphics markers in `--client-horse-trials-profile` in `ports/orbis/run-emulator.py`. For A, remove `cordial-cpu-packed-96m` and `cordial-cpu-packed-page-pool` from the isolated guest data directory with recycling enabled. B and D each enable one of those markers. Changes clear the CPU cache before applying the new policy. The GPU cache remains at its original 64 MiB limit. For detailed results see `build/packedpages-summary.json`, `build/packedpages-route-0.json` through `-7.json`, and `build/packedpages-aggregate.txt`.

Final gameplay eboot SHA256 is `0c68fbd341bba1c590bf97e4a8cbfe1ffefef63dcc1250052381b5e5c251745d`. All 105 host tests passed. The native vertex/pixel fixture passed in `run-yhs4eei4`, and the direct-memory boundary/readback fixture passed in `run-8a3tdeen`. The actual `play-input.sh --horse-trials` entry point reached authenticated Home in an isolated display with a 40-second observation override (`run-_blt922n`). All three gameplay benchmarks and the launcher smoke test completed guest teardown and exited zero. Earlier host runs inside a systemd test service with a 1,024 soft file-descriptor limit failed the unrelated 65,535-descriptor poll test. It passed with the appropriate limit, including the final full suite. The next measured cost to investigate is the GPU vertex upload path (8.64 uploads/frame in C). No physical console or pad test was performed.

## 2026-11-18: Horse Trials movement benchmark after NVIDIA reboot

The loaded NVIDIA module and userspace both report 620.70.06. Direct rendering on the isolated RTX 4090 display at 1280x720/60 passes. The local texture-retirement change in ps4gl-vulkan.c passed the integer vertex GPU fixture in run-_g7y4xi6. The retained host test log records 105 passes.

Compared the local candidate (run-mcv55r3s, eboot SHA256 809ff54916313543cff5ece79585e8b620b0c1715624b995bb7a8a4d0db7c8f1) with the archived run-u32rldi_ binary (rerun in build/texture-reboot-old/emulator-runs/run-s_vqhp3y, SHA256 d9436ac5b304906287966b0eca98294f36818d7354c793b4a3a8f8af8f08d60b). Both used the combined policies documented in CPU_PACKED_RECYCLE.md, deferred flip, a private session, and a 13 GiB memory limit. Candidate ran first. One session per build, camera/spawn and online scene varied slightly.

| Segment | Previous FPS | Candidate FPS | Previous / candidate texture retirement ms per frame |
| --- | ---: | ---: | ---: |
| Spawn, final 600 stationary frames before movement | 29.014 | 30.920 | 2.526 / 2.526 |
| Stationary after a one-second W press | 32.481 | 32.150 | 2.671 / 2.580 |
| Four W/D/S/A circuits, 1.5 seconds per key | 30.884 | 29.802 | 1.974 / 1.907 |

Both clients rendered the yard and acknowledged all movement key releases. On the circuit, draw counts averaged 366.03 / 366.90 per frame and the slowest 30-frame blocks averaged 26.53 / 23.94 FPS. Profiles aggregate 30 frames and cannot establish individual-frame percentiles. The texture change has no demonstrated gameplay gain. It remains an uncommitted experiment.

Candidate vertex packing reached 8.86 ms/frame in its slowest circuit block. An additional detailed circuit on the previous build, after both comparison windows, measured 720 frames and 5.898 ms/frame packing, including 1.923 allocation, 1.874 execution and 1.771 binding. For the next experiment, trace which vertex sizes miss the existing recycling pool during movement and measure frame intervals individually. Raw comparisons are in build/texture-reboot-summary.json and build/texture-reboot-{base-,}{stationary,post,route}.json. The extra trace is build/texture-reboot-base-detail-route.json. Physical PS4 remains untested for this candidate.

## 2026-11-08: repeated approximately 30 FPS with CPU packed-storage reuse

[CPU_PACKED_RECYCLE.md](ports/orbis/graphics/CPU_PACKED_RECYCLE.md) records the
new default-off `cordial-cpu-packed-recycle` policy, exact-size CPU storage
reuse, 32-slot oldest-idle replacement and unchanged shared 64 MiB budget.
Removing the marker restores fresh allocation/free and clears idle blocks.
GPU allocation ownership and pending-draw lifetimes are unchanged.

All 105 host tests, ASan/UBSan/leak checking, Cargo release/full serial
workspace tests and native Vulkan fixture run-2b7c7bpx pass. The native test
refills CPU storage before waiting for an old GPU draw and verifies both old
and updated pixels. Full-pool replacement has a forced-allocation-failure test.

Complete game run-u32rldi_ off/on/off/on: 28.340/29.048/27.979/30.639 FPS;
on windows combined 29.850 FPS. Seven fresh CPU allocations/frame become
seven reuses with zero fresh allocations in both on windows. Pack falls
5.295/5.243 to 4.194/4.172 ms, invalidation 1.896/1.970 to 0.069/0.067 ms.
Rendering and W movement pass. CPU live+idle peak 57.871 MiB; GPU fallbacks
zero, actual native deferred flip=1 and synchronous waits=0 throughout.
All experiment markers removed. Full API clocks remained enabled.
Full 600-second observation, guest finalisers/teardown, exit zero and
runner/display cleanup pass.

Earlier corrected run-pypwk7sl gives 26.981/29.754 FPS but ends normally
at its 480-second deadline during the second off measurement; do not claim
that incomplete series as repeated evidence. First candidate run-133ietu6
exposed obsolete pool sizes excluding new hot sizes; corrected before the
final tests/measurements. Details and exact ELF hashes are in the document.

The approximately-30-FPS emulator milestone is reached for this scene, not a
locked 30 FPS floor or a physical-console result. No PKG/default policy was
switched. The next phase is to prepare a reviewable PS4 test candidate with
the verified combined policies and rollback, then validate hardware separately.
Further performance margin can target measured uniform and texture retirement
work; post-movement 31.005 FPS is a changed view, not milestone evidence.

## 2026-11-08: API clocks cost only 1.6–2.4%; real allocation work remains

Unchanged 70e2e604 binary, run-gc0ki0zh: full/count-only/full/count-only API clocks
with all combined policies (including 4 MiB pages) gives
26.658/27.298/23.407/23.784 FPS, ~19.9–20.1k GL calls/frame. Both modes slow
during the second pair; cause unestablished. Do not claim a stable 27 FPS
baseline or a rendering improvement. Full API timing remains the default.
Rendering/W movement and full 480-second normal teardown/runner/display cleanup
pass. Configuration-only run: no source changes or repeated builds/tests.
Details are appended to ports/orbis/graphics/UPLOAD_PERFORMANCE.md.

NEXT: bounded reuse of invalidated CPU packed-cache payloads. Source review:
ps4gl-pack-cache.inc frees CPU copies on invalidation and allocates them again
on misses; ps4gl-packed-vulkan.h copies them synchronously into separate owned
GPU allocations. Keep CPU cache plus idle retained payloads inside the existing
64 MiB budget, exact-size reuse only, and clear all idle storage on disable/
reset. Verify actual source updates, cache eviction/refcounts, allocation
failure and independent queued GPU owners before repeated game controls.
This is a candidate, not implemented or proven yet. The ~30 FPS goal stays open.

## 2026-11-08: larger transient pages now improve FPS with corrected flips

[LARGE_UPLOAD_PAGES.md](ports/orbis/graphics/LARGE_UPLOAD_PAGES.md) records the
re-evaluation. Opt-in `cordial-upload-pages-large` raises fresh transient pages
to a 4 MiB minimum; default/rollback remains 1 MiB, retained pages unchanged,
256 MiB aggregate ceiling preserved with a standard-size fallback near it.
The old rejected patch was adapted without dropping CPU snapshot-pool coverage.

All 104 host tests, Cargo release/full serial tests and native Vulkan-validation
run-oqsv5vmg pass. Native coverage includes copy/direct immutable pixels,
4 MiB sizing, 255+1 MiB fallback, over-budget failure, complete retirement and
display recreation. Native guest/exit/runner/display cleanup pass.

Game run-bozr8re9 holds the working combined policies on, including typed
packing and prefix suppression. Four warmed same-view 1/4/1/4 MiB controls:
25.135/26.025/24.836/26.446 FPS. Page creates ~10.9/3/~10.9/3 per frame;
retirement 3.248/1.526/3.228/1.587 ms. Both FPS gains repeat (+3.54%, +6.48%).
Every accepted row has native deferred=1 and zero synchronous flip waits.
Uniform copying stays ~1.44 ms; sampled reservations grow 10–11 to 12 MiB.
Rendering and W movement pass. Full 600-second observation, guest finalisers/
teardown, exit zero and runner/display cleanup pass; all fourteen markers
removed. The ~30 FPS goal is still open.

Post-movement detail completes: 1230 frames/28.070 FPS, changed view only.
Pack 4.029 ms; page retirement 1.486, texture retirement 2.694, uniforms 6.628,
API buffer calls 4.788 and pack invalidation 1.243 ms (nested scopes).

NEXT: repeat the existing `cordial-profile-no-api-time` off/on/off/on control
with the combined fast policies including large pages. Earlier API clock
controls at ~8 FPS did not show a repeatable gain, but are not evidence of cost
under the current ~26 FPS configuration. Keep API call counts and frame timing;
do not interpret unmeasured API durations as zero or call instrumentation savings
a rendering optimisation. Then address remaining measured texture retirement or
buffer/packing costs. No physical PS4 test or PKG before the goal is verified.

## 2026-11-08: recreated-display flip bug fixed; repeated ~25 FPS

[DEFERRED_FLIP.md](ports/orbis/graphics/DEFERRED_FLIP.md) records the lifecycle
bug, corrective audit and controls. Joining the game destroyed/recreated the
EGL backend: the bridge kept deferred=1, the new native swapchain started at 0,
and marker policy skipped re-enabling it. Reported flags in several earlier
performance runs were stale. The fix removes the duplicate bridge flag, reads
native state for policy/reporting, and clears pipeline bookkeeping only after
successful full destruction. The default synchronous path remains available.

Instrumented run-zfh4xj0t proves bridge=1/native=0 after recreation. Manual
native-mode off/on/off/on gives 19.780/23.354/19.317/24.211 FPS; long synchronous
flip waits disappear. Rendering/W movement and full 720-second normal cleanup
pass. Native Vulkan-validation run-p97g6s7b passes the full suite and added
restart/two-owner pixel/teardown test. All 104 host tests and Cargo release/full
serial workspace tests pass.

Final run-cjktd9z5 re-enables deferred mode automatically after joining. With
native fetch, GPU recycle, CPU snapshot pool, pipeline, owned transitions,
128 MiB texture cache, sampler variants and uniform detail constant, typed pack
plus prefix suppression off/on/off/on gives 23.407/25.109/23.593/25.150 FPS.
Pack 7.434/6.514/7.528/6.843 ms. All accepted rows show effective deferred=1,
zero same-scope flip waits and zero packed-GPU fallbacks. Rendering/W pass.
Full 480-second observation, guest finalisers/teardown, exit zero and
runner/display cleanup pass; all thirteen markers removed. Post-movement detail
completes at 28.698 FPS, but that changed view is not a goal/control result.
Retirement remains 4.934 ms (pages 2.621, textures 2.115); uniforms 7.026 ms.
These options remain opt-in; ~30 FPS is still outstanding. No physical test/PKG.

NEXT: re-evaluate the bounded 4 MiB transient upload-page candidate under the
correct native deferred mode and the working combined policies. Its old FPS
rejection was measured with the stale flag/synchronous waits; page retirement
still costs about 2.5–2.8 ms/frame. Patch remains build/large-pages-rejected.patch.
Preserve the default/rollback and repeat same-process controls before retaining
that candidate. Do not treat earlier CPU savings as proven FPS gains here.

## 2026-11-08: combined GPU reuse saves another 1.5 ms, FPS still ~20

[COMBINED_GPU_REUSE.md](ports/orbis/graphics/COMBINED_GPU_REUSE.md) records
run-mxpb261s with scaled native fetch held on and allocation recycle off/on/off/on.
FPS 19.855/19.756/19.936/19.748, pack 9.155/7.638/9.151/7.679 ms. Ten new
GPU-cache allocations/frame become ten reuses, zero fallbacks and 41.967 MiB
peak retained. Draw cost falls, present wait grows; no FPS gain claimed.
Rendering/W movement pass. Full 720-second observation, finalizers/teardown,
exit zero and runner/display cleanup pass; all eleven markers removed.

Fixed the actual test bounds: CLI and guest observation now 1–900 seconds;
CLI emulator timeout 1–1200. Defaults unchanged. First two launches rejected
arguments before any guest and cleaned up; final 720/810 run succeeds. Client
probe rebuild, packed-recording two-owner host test, Cargo release/serial tests
pass. This harness change is not a rendering optimisation.

Audit: typed CPU packing was OFF throughout recent native-fetch controls;
`cordial-pack-typed` remains opt-in. Do not call the tested configuration every
previous optimisation combined. Full post-movement detail: prefix 1.240 ms,
float fallback 0.386, page retirement 2.568, uniforms 7.154, queue present 14.946;
see doc for nested timing limitations.

NEXT: combine typed fallback + prefix-zero suppression with native fetch and
GPU recycle, using repeated same-view controls. Reassess the bounded 4 MiB
upload-page candidate if necessary under accumulated savings (old patch remains
build/large-pages-rejected.patch); its earlier rejection was FPS-only, not an
ownership failure. Preserve native validation/owner pins/budgets. 30 FPS remains
unmet; no physical PS4 test.

## 2026-11-08: scaled native fetch plus fixed copies saves CPU time

[SCALED_VERTEX_FETCH.md](ports/orbis/graphics/SCALED_VERTEX_FETCH.md) extends
`cordial-native-vertex-fetch` to USCALED/SSCALED and specialises immutable raw
copies by width. Default off; donor unchanged. 104 host tests, ASan/UBSan,
Cargo release/serial workspace and native Vulkan run-7sx6dmfk pass. Native
pixel controls include signed/unsigned extremes, widths, cache switches,
VertexID, fallback and extra instance rows. Normal native cleanup verified.

Game run-t6g5yqgo off/on/off/on: 19.893/19.961/19.831/19.893 FPS, 870 frames
per window. Pack 10.777/8.622/10.045/8.149 ms: saves 2.156/1.896 ms, but
present wait grows. Rendering and W movement pass. Full 600-second observation,
normal finalizers/teardown, exit zero and runner/display cleanup pass; markers
removed. Optional post-movement detail window was interrupted by normal stop
and is not a complete control. No meaningful FPS gain or
30 FPS claim. First generic-copy candidate run-c8or4hye completed its four
windows but the optional detail/movement script ran into normal observation
shutdown; that limitation and final replacement run are documented explicitly.

NEXT: combined controls with existing completed GPU packed allocation recycle
under current two-owner pipeline, then prefix-zero suppression. Initial
candidate made ~9 new GPU cache allocations/frame. Do not reuse old single-
owner measurements as current proof. Keep all pending-resource ownership
checks, normal rollback and repeated controls. If adding a post-series detail
window, budget at least 720 observation seconds or omit it; two 600-second
runs reached normal stop during the optional fifth window. No physical PS4 test.

## 2026-11-08: conversion partition identifies the next substantial path

[VERTEX_PACK_SHAPES.md](ports/orbis/graphics/VERTEX_PACK_SHAPES.md) records a
partition of existing detail clocks without extra clock reads. Native and host
checks pass, including 104 host tests, ASan/UBSan, Cargo release/serial tests and
Vulkan-validation run-q8xlop33 with normal cleanup.

Game run-i_eja32m detail off/on/off/on: 19.625/19.705/19.633/19.741 FPS.
Scaled narrow integer-to-float work takes 2.493/2.478 ms/frame, ~82% of conversion,
writing 1.816/1.813 MB/frame with no missing components. Float expansion ~0.491
ms; normalised narrow only ~0.05 ms. This explains the prior experiment's low
coverage. No FPS improvement claimed. Rendering and W movement verified; a
slow-connection warning appears in post-series captures. Markers removed.
Full 600-second observation, guest finalizers/teardown, exit zero and runner/
display cleanup pass.

NEXT: extend native fetch to USCALED/SSCALED for unnormalised byte/short float
inputs. Donor buffer compatibility supports channel types but Vulkan format table
lacks entries. Add local mapping in prepare-vertex-driver.py command overlay,
byte sizes and shared format selection; native pixel/fallback/cache/VertexID
proof before game controls. Do not edit donor checkout. Goal remains ~30 FPS;
this ~2.5 ms opportunity alone is insufficient to claim completion.

## 2026-11-08: native narrow vertex fetch validated, no FPS gain

[NATIVE_VERTEX_FETCH.md](ports/orbis/graphics/NATIVE_VERTEX_FETCH.md) records the
new default-off `cordial-native-vertex-fetch` experiment. Native conversion for
normalized/integer byte/short inputs retains immutable snapshots and widened
stride; unsupported/default/divisor cases use CPU fallback. No donor edits.
104 host tests, real-packer ASan/UBSan, Cargo release/serial workspace tests and
native Vulkan-validation run-5xma50g1 pass, including cleanup.

Horse Trials run-zzmq8ydt off/on/off/on: 19.474/19.361/19.795/19.802 FPS.
Only about 40 kB/frame uses native conversion; pack time remains about 8 ms.
No FPS gain claimed. Rendering and W movement pass; markers removed. Full 600-second observation,
guest finalizers/teardown, exit zero and runner/display cleanup pass.
NEXT: remaining format/conversion and copy-volume diagnosis, then consider
scaled native formats or compact snapshots. Keep this opt-in, not default.
30 FPS remains unmet; no physical PS4 test.

## 2026-11-08: completed CPU snapshot pool verified, FPS gate still unmet

[SNAPSHOT_POOL.md](ports/orbis/graphics/SNAPSHOT_POOL.md) records opt-in
`cordial-snapshot-pool`. Two idle arrays of at most 1024 records each; completed
metadata only, all resources/pins retired before pooling. GPU pages unchanged.
103 host tests + real retirement ASan/UBSan pass. Native run-9u7nlyc1 passes
pixels, scheduled owners, readback/reset and normal cleanup. Cargo release and
full serial workspace tests pass; initial parallel plugin-test hang documented.

Game run-7djakzrv off/on/off/on: 19.735/19.795/19.641/19.897 FPS. Five new
metadata arrays/frame fall to zero; draw time 25.495/23.035/26.093/22.560 ms,
but queue-present wait grows. Do not claim a meaningful overall FPS gain.
Keep opt-in for combination with a larger vertex-preparation change, not default.
Rendering/W movement pass; all eight markers removed. Full 600-second
observation/teardown, guest pass, exit zero and runner/display cleanup complete.
Raw evidence/hashes in doc.

NEXT: original-format immutable vertex snapshots/native fetch conversion to
attack CPU packing. create_pipeline currently forces packed 32-bit formats/stride;
draw selects pipeline early, validates source ranges then uploads packed data.
Adapt the Cordial driver overlay's format-byte guard, never donor checkout.
Preserve VertexID, defaults/constants/divisors, budget/failure and two-owner
lifetime semantics; retain current packing as fallback. Validate native pixels
before controlled game comparison. This larger path is not implemented yet.
30 FPS remains unmet; no physical PS4 test.

## 2026-11-08: 4 MiB transient upload experiment rejected

UPLOAD_PERFORMANCE.md records run-2nm1a0xq: 1/4/1/4 MiB windows measured
19.702/19.750/19.679/19.824 FPS. Creates fall 10 -> 3/frame, retirement falls
about 2.60 -> 1.30 ms, but QueuePresent grows about 6.6–7.0 -> 9.0–9.4 ms.
No meaningful overall gain; candidate removed and c341ae95 implementation
restored. Local patch/ELFs and raw evidence remain under build/large-pages-*.
103 host tests, Cargo checks and native candidate validation passed; restored
source rebuilds and 103 restored host tests pass. Rendering/movement and full
600-second observation/exit-zero/runner-display cleanup pass. Markers removed.

NEXT: bounded reuse of completed CPU snapshot-record arrays, independently of
GPU upload pages. A 2,399-sample user CPU profile implicates memory map/free
cost; load-base-corrected guest stacks identify upload-page destruction and
ps4glBufferFree. reserve_snapshot grows large CPU metadata and retirement frees
it each frame. Inspect owner transfer/reset/destroy before changing retention.
See latest UPLOAD_PERFORMANCE.md section for limitations. No new FPS gain and
30 FPS still unmet; earlier 22–23 FPS measurements remain session-specific.

## 2026-11-08: deferred flip experiment reaches 22–23 FPS

[DEFERRED_FLIP.md](ports/orbis/graphics/DEFERRED_FLIP.md) records the new opt-in
`cordial-defer-flip` marker, effective with `cordial-frame-pipeline`. One pending
CPU flip can overlap CPU recording; matching-image GPU submission, later flips,
mode changes and shutdown explicitly drain it. Native safe-render packets stay.
Failures poison ownership rather than permitting reuse. Default is unchanged.

103 host tests, frame/swapchain ASan/UBSan, Cargo release/workspace tests pass.
Native run-yvbh6fxo passes with Vulkan validation, guest pass, exit zero and
runner/display cleanup. Horse Trials run-n1fckbvo gives off/on/off/on
19.103/22.116/19.558/23.049 FPS, 810/960/870/1020 accepted frames, paired gains
15.77%/17.85%. Combined rates 19.336 off/22.587 on. Rendering and W movement
pass. Existing event-duration counters cannot correlate waits across deferred
QueuePresent scopes; do not interpret their zero as zero flip latency.

NEXT: post-movement diagnostic (not comparable fifth FPS window) finds packing
7.500 ms, uniforms 8.119 ms and retirement 5.487 ms. Pack conversion is 2.781,
prefix zeroing 1.066, binding 1.607; uniform reserve 1.832/upload 3.069; retirement
pages 2.799/textures 2.178 ms. Preserve nested timing relationships. Review
historical upload-page reuse regressions before trying retention. All eight
measurement/policy markers have been removed.

Full 600-second observation and teardown complete: guest pass, emulator exit
zero and runner/display cleanup complete.

30 FPS remains unmet. Candidate hashes, rollback and local evidence paths are
in DEFERRED_FLIP.md. No physical PS4 or package test.

## 2026-11-08: two-slot bridge measured at 18.1 FPS; still below target

[FRAME_PIPELINE.md](ports/orbis/graphics/FRAME_PIPELINE.md) documents the opt-in
`cordial-frame-pipeline` marker. The bridge enqueues current before presenting
older, alternates owners, uses global sync serials and a summed presentation
counter, and drains in order for reads, mode changes, reset and stop. It selects
owned texture barriers and, for fully wrapped profiled runs, asynchronous fences.
The current-slot pending guard remains; its measured frequency matters.

103 host tests, pipeline ASan/UBSan and Cargo release/workspace tests pass.
Native run-hoit_8s0 verifies scheduled red/blue textured frames, old fences after
reuse, queued-image readback and disable drain. Run-vgy6fjpp also verifies empty
toggles, reset with a queued image and shutdown with a queued image. Both full
Vulkan-validation fixtures pass with exit zero and runner/display cleanup.
The subsequent profiling-policy line enabling guarded async fences automatically
is exercised by the game comparison; native entrypoints do not run that branch.

Horse Trials run-cj2tzeug off/on/off/on: 13.475/18.097/12.731/18.076 FPS,
570/780/540/780 accepted frames. Four 45-second windows after 15-second warmups,
10 Hz input. Both on windows have one async fence/frame, zero pending guards
and about 0.0007 ms fence wait versus 16.49/17.06 ms off. Paired gains are
34.30%/41.99%, with varying scene draw counts; no fixed hardware gain claimed.
Rendering, W movement and automatic release pass. All six markers removed.
Full 600-second observation, teardown/finalizers, guest pass, exit zero and
runner/display cleanup complete without forced cleanup. Exact hashes and local
measurement/capture paths are in FRAME_PIPELINE.md. Pipeline stays opt-in.

NEXT: reduce the remaining ~55.26 ms/frame toward 33.33 ms. First on window:
draw 29.208 ms includes packing 11.190 and uniforms 8.644; present 12.385 ms
includes queue present 8.306 and retirement 4.079. Queue present is mostly
flip-event wait (8.287 ms), not fence wait. Retiring transient upload pages costs
2.603 ms and uniform upload 2.967 ms. Investigate native flip-wait placement or
CPU preparation. Revisit UPLOAD_PERFORMANCE.md's retained-page caveats before
trying cordial-upload-pages-retain with the two owners. Do not sum nested costs.
30 FPS remains unmet. No physical PS4 or new PKG test.

## 2026-11-08: draw-owned texture barriers verified in native tests

[OWNED_TEXTURE_TRANSITIONS.md](ports/orbis/graphics/OWNED_TEXTURE_TRANSITIONS.md)
documents the opt-in `cordial-texture-owned-transitions` marker, default off.
Texture construction defers the layout barrier until every texture for the draw
has succeeded. Commit pauses/resumes the same LOAD/STORE pass and records the
barriers in the frame's command buffer, without a separate queue submission or
wait. Failed preparation records nothing; committed images remain owned by the
recording. Active queries and unmanaged draws retain the synchronous fallback.

102 host tests, owned-transition ASan/UBSan, Cargo release/workspace checks pass.
Native run-kljouw0f passes with 200 owned barriers. Final run-h4a78208 adds 3D/cube
coverage and two independently submitted frames with new sampled textures;
red/blue readbacks, independent resources/retirement and at least two owned
barriers pass. Later fixture checks report another 201 owned barriers. Full
Vulkan-validation fixture, guest pass, exit zero and display/runner cleanup pass.
Exact tested ELF hashes are in the note; the only later production edit is a
comment describing both transition paths. No physical console or PKG test.

Horse Trials run-uvv2xqud off/on/off/on: 14.095/14.560/14.248/14.348 FPS,
600/630/630/600 accepted frames at 10 Hz input (45 seconds after 15-second warmup).
Texture wait is 0.1162/0/0.1154/0 ms/frame; owned barriers advance 0/1/0/1 per
frame. Aggregate +2.00%, with variable paired gains and slightly differing draw
counts; retain opt-in/default-off. Rendering, W movement and release pass, and
all five policy/diagnostic markers are removed. Details/raw evidence paths are
in the linked note. Full 600-second observation, teardown/finalizers, guest pass,
exit zero and runner/display cleanup are confirmed. The tested game remains
serial and far below 30 FPS.

NEXT: integrate the two frame slots in gl_bridge.c, then measure the actual
pipeline. begin_frame/finish_commands/insert_sync/wait_sync and all readback,
activation, reset and stop entrypoints currently address one `frames` owner.
Replace slot-local presentation accounting with a bridge total. GL fence tokens
need monotonic bridge serials mapped to the submitted owner/serial; preserve old
fence completion across slot reuse. Readback and finish drain preceding work,
but retain acquired images until their ordered presentation. Reset/stop retire
both owners and discard idle retained pages before clearing context accounting.
Enqueue the current image before presenting the previous one; enable the owned
texture path for that experiment and account for active-query serial fallback.
Harvest upload/draw profile counters at submit rather than unrelated retirement.
The game bridge remains serial and the 30 FPS goal remains unmet.

## 2026-11-08: native two-owner submission verified; game bridge still serial

[TWO_FRAME_OWNERS.md](ports/orbis/graphics/TWO_FRAME_OWNERS.md) records the internal
frame-owner experiment and fence-owned queue epilogue packets. Two native draw
recordings are queued before waiting on either rendering fence, with distinct
swapchain images, upload buffers and descriptor pools. Readbacks are red/blue
as expected; each owner presents and retires independently. The game scheduler
still uses one owner. This is ownership/rendering evidence, not an FPS gain.

101 host tests pass, including independent fence completion, reverse retirement,
active-B preservation, retained pages, active-query rejection and failed-idle
retention. Frame-owner and generated queue/sync tests pass ASan/UBSan. Native
run-i7dxn6qv passes the full fixture with Vulkan validation and clean exit/cleanup.
Cargo release build and workspace tests also pass. Exact tested ELF hashes are
in the linked note. Two later source comment corrections do not change code.

Game regression run-y82cx48f renders Horse Trials and passes W-key movement
with automatic release acknowledged. A 45-second warmed window at 10 Hz input
contains 600 accepted frames: 13.803 FPS, 425.700 draws/frame. Draw 30.273 ms,
packing 11.798 ms, uniforms 8.747 ms, textures 3.630 ms, fence wait 15.468 ms,
present 12.092 ms, retirement 3.998 ms per frame. Child costs are nested; do not
add them to the draw parent. The view differs slightly from the prior run and
this is a single regression window, not an attributed gain. Volume slice-major
is default-on; packed-cache, 128 MiB texture cache and sampler variants are on
for the measurement. All four diagnostic/policy markers are removed afterwards.
Full observation, activity teardown and finalizers complete; guest pass, exit zero
and runner/display cleanup are confirmed without forced cleanup.
The first run-ksgqdui_ only reached the detail page before its observation ended;
it exits cleanly but supplies no accepted game-world FPS window.

NEXT: wire two bridge slots behind an opt-in switch. Enqueue the current frame
before presenting the previous one; retain safe-render/image ownership. Use
bridge-wide sync serials/presentation counts, drain all earlier work for reads
and finish, and retire both slots before context reset. Integrate texture barriers
into owned recordings outside render passes: the current per-image queue wait
would drain A during B preparation. Close frame profile counters at submit.
Then run repeated warmed game off/on controls. CPU packing remains another major
target. The 30 FPS gate remains unmet; no physical PS4 test or new PKG.

## 2026-11-08: explicit retirement verified; isolated display recovered

[EXPLICIT_RECORDING_RETIREMENT.md](ports/orbis/graphics/EXPLICIT_RECORDING_RETIREMENT.md)
contains code contract, exact tested ELF hashes and evidence. Retirement now
takes a completed bundle explicitly, preserving an active second recording and
its upload/texture counters. Reusable pages remain in their owning bundle.
The existing serial wrapper delegates to it; no frame overlap is enabled yet.

99 host tests pass. The production-linked retirement test, also ASan/UBSan,
checks descriptors, owned textures, shared packed/texture caches, targets/depth,
queries and retained/transient upload pages while B remains active unchanged.
Native run-ufbu5gq2 passes the full fixture with Vulkan validation and exit zero,
runner/display cleanup. This is real serial GPU evidence plus host two-owner
retirement evidence, not proof of concurrent GPU submission.

The isolated GPU display recovered without stopping unrelated jobs. Combined
query/retirement game run-96pzyhem passes rendering, W-key movement and release.
45-second warmed window: 630 accepted frames, 14.258 FPS, 421.660 draws/frame.
Spawn view is slightly forward/fewer draws than prior run; no attributed gain.
All markers removed; full 360-second observation/finalizers complete, exit zero
and runner/display cleanup. This supersedes the pending game check on the older
query-only binary with evidence on this combined final build. Still below 30 FPS.

NEXT: implement the opt-in two-slot frame experiment, not another global resource
swap. Preserve per-owner completion plus bridge-wide sync serial/presentation
counts, and drain earlier submissions for synchronous reads/finish and active
queries. The texture uploader currently submits/waits on the same queue for each
new image: integrate owned barriers outside render passes or it will drain A
while preparing B. The donor's shared queue epilogue needs submission ownership;
defer presentation while retaining native safe-render/image ownership rules.
Published program/pipeline handles already remain stable until context teardown.
After true overlap, CPU vertex preparation remains a major target. No physical
PS4 testing until approximately 30 FPS is actually demonstrated with controls.

## 2026-11-08: exclusive query ownership; game regression pending display recovery

[QUERY_RECORDING_PINS.md](ports/orbis/graphics/QUERY_RECORDING_PINS.md) documents
exclusive per-recording query pins, resolution of the submitted bundle, scoped
retirement and the reset-before-failed-begin case. All 98 host tests and query
ASan/UBSan pass. Native run-mnkke79r passes the full fixture with Vulkan validation,
exit zero and runner/display cleanup. Exact ELF hashes are in the note.

The existing emulator does not supply the donor's ZPASS result. The fixture
verifies real VK_NOT_READY -> unavailable, GL_INVALID_OPERATION and untouched
result output, plus real submit/present lifetime. No fabricated query values.

GAME REGRESSION IS PENDING for this binary. Two isolated display starts crashed
in Xwayland/glxinfo with GL_OUT_OF_MEMORY before run-emulator or Roblox began.
Both owned compositor cleanups completed. Host GPU snapshot: 21014/24564 MiB used
with unrelated AI/graphics processes left untouched. Retain logs under
build/query-pins-game-display and build/query-pins-game-retry-display. Do not count
these as game failures or game tests. Latest valid game evidence is still the
previous target-pin commit (14.046 FPS, single regression window).

NEXT: recheck available GPU display state and run the pending game regression.
Then design two frame/resource slots with per-owner serials and explicit drain
for synchronous readback and active queries; retirement must not overwrite an
active context recording. Program relink is already rejected and published native
pipeline handles remain until context teardown; preserve these existing guarantees.
The shared donor queue epilogue and deferred presentation still need ownership.
No actual overlap enabled; 30 FPS is still the active mission, no physical PS4.

## 2026-11-08: target/depth/attachment recording ownership

[TARGET_RECORDING_PINS.md](ports/orbis/graphics/TARGET_RECORDING_PINS.md)
describes the new per-recording references and partial-creation failure cases.
Collection now retains native generations referenced by any recording, even
when GL storage names have changed, and retires framebuffers before their images.
Creation commits/pins before commands; copy/blit and sampled target views also pin.
The serial/detached-owner guards remain: this does not yet enable overlap.

97 host tests and ASan/UBSan ownership tests pass. Native run-kv2ti8ae passes the
full fixture with Vulkan validation, including 40 live target pixels and real
submit/present transfer/release of color/depth/attachment pins. Exit zero and
runner/display cleanup complete. An earlier new fixture's direct backend
readback missed bridge synchronization; corrected to the actual dispatch path.

Game regression run-2xrruhpe: warmed 45-second window accepts 600 frames at
14.046 FPS and 432.903 draws/frame. Rendering, movement and key release verified;
all temporary markers removed. Single observation only, no attributed speedup.
Full 480-second observation, teardown/finalizers and runner/display cleanup
complete with exit zero. Exact ELF hashes and local evidence paths are in the note.

NEXT: queries still use global recorded/pending flags and completion. Their
reset command is recorded before target preparation can fail, so pin the pool
before reset, not only on successful query begin. Resolve/release only the
specific recording's query set. Keep serial scheduling until query ownership,
program/pipeline mutation, synchronous readback, donor shared queue epilogue
and deferred presentation are all covered. CPU packing still needs substantial
savings; 30 FPS remains the active mission, with no physical PS4 test yet.

## 2026-11-08: slice-major volume packing is now default

[Implementation and controls](ports/orbis/graphics/VOLUME_SLICE_PACKING.md).
The thin uploader precomputes checked origins for at most 1024 XY tiles,
finishes one independent depth slice at a time, and uses 16-byte row groups
only where the oracle proves contiguous addressing. The old path remains for
unsupported/large planes; destination clear and output format are unchanged.
`/data/cordial-volume-slice-major-disable` restores the old traversal.

96 host tests pass on candidate and final builds. Native run-94h5p5sj compares
complete output/guards/padding against the per-texel oracle, including the real
128x128x64 shape; old/candidate microbenchmark 2.017/0.626 ms excludes clearing.
Final run-7km98ldx verifies default-on plus off/on GPU volume pixels and the full
fixture with Vulkan validation. Both exit zero with runner/display cleanup.

Candidate game run-xjwffwm_ off/on/off/on: 12.826/13.333/12.882/13.433 FPS;
texture work 5.286/3.950/5.219/3.928 ms/frame. Aggregate +4.11%, paired gains
3.95%/4.28%. Separate same-position trace medians: pack 3.941 to 3.097 ms,
allocation/finishing nearly unchanged. This includes clear/first-write cost.
Final default game run-izrg9j85 on/off/on: 12.996/12.716/13.053 FPS;
texture work 3.815/5.201/3.946 ms/frame. Policy and rollback proven on final ELF.
Both verify rendering/movement/release, remove all markers, complete observation,
teardown/finalizers with exit zero and runner/display cleanup. Exact final ELF
hashes and artefact paths are in the linked note. No new PKG or physical PS4.

NEXT: resume target/depth/attachment recording ownership to enable actual frame
overlap safely. Packed-buffer and persistent-texture pins already exist; target
collection still relies on current GL references and unconditionally destroys
attachment framebuffers. Cover barriers/transfers and partial creation failures,
not just render-pass binds, before any second frame slot. Query mutation guards,
shared queue epilogue and deferred presentation also remain. Production is serial.
Even hiding all measured wait/present in the latest candidate leaves ~45.4 ms
(~22 FPS), so roughly 12 ms more CPU preparation savings are also needed.
Vertex packing (~11.5 ms) remains a large target; residual volume packing includes
clear/first-write cost, so allocation-phase timings alone do not dismiss reuse.
30 FPS remains the full active mission.

## 2026-11-08: texture sampler variants and volume bottleneck identified

[Controls and evidence](ports/orbis/graphics/TEXTURE_SAMPLER_VARIANTS.md).
Bounded `/data/cordial-trace-texture-builds` emits 64 cache-miss metadata records
per toggle plus tiled-build phases, without pixels. Diagnostic run-qak56k7_
identifies one changing GL_RG8 volume (128x128x64, 4 MiB native backing) and two
unchanged 1x1 textures rebuilt each frame. Full observation/teardown/finalizers
complete, exit zero and runner/display cleanup; movement/release verified.

The cache admission/retirement predicate mistakenly requires sampler overrides
to match the base texture's filters/wraps. Optional
`/data/cordial-texture-sampler-variants` retains snapshots by live content
identity; full-key lookup, pins, budget, deletion and revision guards remain.
96 host tests, ASan/UBSan policy tests and native run-_6de74dt with Vulkan
validation pass. Native repeated sampler frames prove one redundant variant
build/frame with old policy and zero after warming with the new policy.

Game run-wqujzv4z repeated off/on/off/on: 12.730/13.250/12.000/13.437 FPS;
texture builds 3.004/1/3.004/1 per frame. Aggregate observed +7.93%, but present
time varies and an off window has an outlier; do not attribute the whole change
to this policy. Rendering/movement/release verified with variants enabled.
The world capture has a slow-connection warning. Keep opt-in for now.
All markers removed; 600-second observation/teardown/finalizers complete,
exit zero and runner/display cleanup complete.
A post-window trace confirms the two unchanged textures no longer upload.
Volume phase medians: allocation 0.270 ms, packing 3.876 ms, finish 0.173 ms.
Exact tested ELF hashes and raw paths are in the linked note.

NEXT CPU WORK: thin volume packing, including the full-allocation memset.
`ps4gl-thin-upload.h` traverses tile then depth, jumping across 64 slices;
try slice-major traversal/contiguous row chunks, oracle byte comparison at the
actual 128x128x64 shape, edge/padding/guard cases and native volume pixels,
then repeated game controls. Do not replace changing revisions with stale data.
Default production scheduling is still serial; target/depth/attachment pins,
query mutation guards, queue epilogue and deferred present remain outstanding.
30 FPS remains the active mission. No new PKG or physical PS4 test.

## 2026-11-08: unused vertex prefix zero-fill experiment measured

[Implementation, controls and evidence](ports/orbis/graphics/VERTEX_PREFIX_ZERO.md).
Default-off `/data/cordial-pack-skip-prefix-zero` avoids clearing unreachable
per-vertex prefix bytes, keeps original indices and initialises instance and
constant fields. Policy belongs to CPU cache keys; toggles clear that cache and
restart timing intervals. Removing the marker restores zero-fill.

96 host tests pass. Full native run-2g8wsrdp with Vulkan validation passes poisoned
upload/pixel assertions for zero/skip policies, indexed/arrays, instancing,
constants and vertex IDs; exit zero and runner/display cleanup complete.
Game run-dr_ki8z7 has complete warmed off/on/off/on windows at 10 Hz:
12.403/12.670/12.770/12.938 FPS. Paired gains 2.15%/1.32%, aggregate +1.70%;
pack time falls by 1.719/0.833 ms. Rendering and movement/release verified with
candidate enabled. Exact hashes and local artefact paths are in the linked note.
Separate detail windows show prefix time 1.098 to zero ms and pack execution
5.325 to 4.282 ms, but no FPS gain after movement (presentation varies). All
markers removed; observation/teardown/finalizers complete, exit zero and both
runner/display cleanup complete.

Keep opt-in pending broader cache reuse/pressure coverage and promotion decision.
Next CPU target: three texture builds/frame persist despite no cache rejection
or eviction, with texture work ~5.8 ms/frame. Add bounded category/dimensions/
revision diagnostics before selecting reuse or upload changes. For actual overlap,
target/depth/attachment recording pins, query mutation guards, queue epilogue
ownership and deferred presentation remain outstanding. Production remains serial.
30 FPS is still the active mission; no physical PS4 test or new PKG.

## 2026-11-08: persistent texture-cache references belong to recordings

[Implementation and evidence](ports/orbis/graphics/TEXTURE_RECORDING_PINS.md).
Persistent texture-cache borrows pin each slot once per recording. Frame-local
copies share the existing reference. Pins move with the submitted bundle and
completion drops only that owner's references. Stale/full retirement, admission
eviction and budget shrink preserve referenced entries; admission cannot count
them as reclaimable. Shrinking can defer cleanup until the last owner completes.
The serial frame guard remains; this is not an enabled overlapping pipeline.

96 host tests and ASan/UBSan texture policy tests pass. Native run-j01cg8i3
passes 33-texture pin/transfer/release assertions at both working-set sizes,
all pressure/reload pixel tests and the full fixture with Vulkan validation,
exit zero and display cleanup. Client/integer native targets build; exact hashes
are in the linked note.
First game run-bksan5a6 ends normally but its last control window exceeds the
observation period; that incomplete window is excluded. Final run-bmkn9g_r uses
600 seconds and verifies rendering/movement/release. A warmed 45-second window
measures 12.771 FPS, 435.73 draws/frame, optional GPU cache and 128 MiB textures.
A separate pack-detail window identifies 6.144 ms execution (3.406 conversion,
1.436 prefix zeroing, 1.200 exact copies), plus 3.245 ms binding. These are nested
timings, not an FPS improvement. Markers are removed. Observation, teardown
and finalizers complete with emulator exit zero and runner/display cleanup.

Next: render-target, attachment and depth-store references currently depend on
context-wide collection. Preserve GPU objects used by each recording across
GL deletion/reallocation. Audit query reuse/results and rare mutation paths for
completion guards before enabling a second frame slot. Queue epilogue and
presentation ownership remain outstanding. A concrete CPU candidate is unused-prefix zero-fill (1.436 ms/frame in the new
detail window): validate referenced vertex/instance rows and gl_VertexID before
a guarded off/on experiment. See PERFORMANCE_30FPS.md for conditions and why
ideal overlap alone cannot reach 30 FPS.
30 FPS remains the full active mission. No physical PS4 test or new PKG.

## 2026-11-08: GPU packed-cache references belong to recordings

[Implementation and evidence](ports/orbis/graphics/PACKED_RECORDING_PINS.md).
Each recording carries a 512-bit deduplicated cache-pin set. Cache usage counts
owners; completion releases only its own pins, preserving another recording
through invalidation, eviction pressure and recycle. Pins move with the existing
resource bundle; a pin-only bundle cannot be overwritten. The serial scheduling
guard remains. GPU cache remains optional; its budget/policy are unchanged.

95 host tests pass, including real cache paths with simulated Vulkan storage;
ASan/UBSan cache and frame-owner tests pass. Native run-uf2oopzt passes actual
pin-transfer assertions and full graphics pixels/recycle/pressure coverage with
Vulkan validation, exit zero and cleanup. Exact hashes are in the linked note.
Initial game run-e5fzza1e exits status 1000/process 232 during client dlopen,
before constructors-returned/JNI/activity rendering. Logs inspected and cleanup
verified before an identical-artifact isolated retry; cause remains unresolved.
Retry run-wf6bjonq renders Horse Trials and verifies forward movement/release.
A warmed 45-second input window measures 14.167 FPS (425.91 draws/frame), with
optional GPU cache/128 MiB textures and FIFO/60 Hz at 1280x720. Post-window
captures show a slow-connection warning. This is a regression observation,
not a controlled gain or acceptance result. Temporary markers are removed.
Observation, teardown and finalizers complete, emulator exit zero and both
runner/display cleanup complete.

Next ownership dependency: persistent texture-cache borrows need per-recording
pins and eviction/trim protection. Query flags, targets and queue/presentation
resources also remain shared. Preserve serial guards until all dependencies are
covered. CPU preparation must still drop substantially as well as overlapping
work; the latest budget in PERFORMANCE_30FPS.md makes that explicit.
30 FPS is the full active mission. No physical PS4 test or new PKG.

## 2026-11-08: submitted recording resources now have an explicit owner

[Implementation and verification](ports/orbis/graphics/RECORDING_RESOURCES.md).
Snapshots, upload pages and frame texture-index metadata move together into
PS4GLFrameOwner on submission. Source is cleared; occupied destinations are
rejected. Timeout/replay retain the bundle; resume/present/quiesce restore it
only after completion. Detached resources block context-wide retirement and
a second frame owner against the same context. Aggregate upload accounting
remains shared, preserving the existing budget. Scheduling is still serial.

94 host tests and ASan/UBSan frame-owner tests pass. Corrected native
run-r6es_r9f and final run-plprufk9 pass the full graphics/pixel fixture with
Vulkan validation, exit zero and display cleanup. Initial run-a2zft6kf stopped
at an old test assertion inspecting the context instead of the submitted owner;
its resource lifetime check now follows the actual owner. Client/integer native
targets build; exact hashes are in the linked note.
Game run-nt3854sc verifies world rendering and forward movement/release. A warmed
45-second input window contains 20 complete timing intervals: 13.991 FPS,
436.38 draws/frame, optional GPU packed cache and 128 MiB textures, FIFO/60 Hz.
This single regression window does not establish a speedup (spawn/draw count
also differ). Temporary markers are removed. Full observation, teardown and
finalizers complete; emulator exit zero and runner/display cleanup complete.

Next concrete dependency: replace GPU packed-cache's global used reset with
recording-specific pins (deduplicated per recording). Completing A must leave
an entry used by B protected from invalidation, recycle and eviction. Then
cover persistent texture borrows, query state and render-target references;
only after those tests may the serial detached-owner guard be opened for a
second slot. Queue epilogue and presentation ownership still need separation.
30 FPS remains the full active mission; no physical PS4 test or new PKG.

## 2026-11-08: swapchain ownership and fence completion prerequisite

[Implementation, reproduced failures and verification](ports/orbis/graphics/SWAPCHAIN_OWNERSHIP.md).
Pinned generated overlays fix early reuse of acquired images, propagate native
flip failures, avoid duplicate flip-counter increments and respect pending GPU
presentation semaphores. Fresh/reset fences no longer falsely report complete;
CPU acquisition completion is respected by GetFenceStatus. Donor files and
archive remain unchanged. Presentation is still blocking; no overlap enabled.

94 host tests and both new ASan/UBSan tests pass. Native run-k9hcdj_y caught the
fresh-fence defect; corrected run-y0k_ah61 passes the acquisition/timeout tests
and the full graphics pixel suite with Vulkan validation, exit zero and display
cleanup. Client/integer native targets build. See linked note for exact hashes.
Game run-kmf_xwea verifies Horse Trials rendering and forward movement/release.
After warmup, 18 complete windows measure 13.001 FPS at 429.82 draws/frame,
with optional GPU packed cache and 128 MiB textures, FIFO/60 Hz at 1280x720.
This is a single regression measurement, not a demonstrated FPS improvement.
Temporary markers are removed. Observation, activity teardown and finalizers
complete, emulator exit zero and both runner/display cleanup complete.

30 FPS remains an active mission. Next: independent retirement bundles for
recording resources, initially under synchronous scheduling, then a second
recording slot and safe presentation/queue-epilogue ownership. See
PERFORMANCE_30FPS.md for the specific context-wide retirement dependencies.
No physical PS4 test or new PKG.

## 2026-11-08: frame texture index enabled; 30 FPS mission remains active

[Implementation, controls, exact artifacts and all comparisons](ports/orbis/graphics/TEXTURE_FRAME_INDEX.md).
An index of immutable earlier snapshot records replaces repeated full-frame
sampler scans. Current growing record stays directly searched. Full keys and
persistent-owner priority preserved; index-based links survive relocation;
retirement resets the index. Default on; /data/cordial-texture-frame-index-disable
under frame profiling restores the legacy path. No GPU lifetime change.

92 host tests and ASan/UBSan differential index tests pass. Native Vulkan
run-akgf9i7_ and final run-zfdztd9l pass texture pressure/pixel off/on and full
remaining graphics fixtures. Client/integer targets build.
Initial game run-rhcm65ep has complete 128 MiB 45-second and 64 MiB 25-second
off/on/off/on series. At 64 MiB paired gains +4.20%/+4.07%, lookup ~4 -> 0.13 ms.
Final artifact run-8hexxi21 repeats both: 128 MiB enabled 12.337/13.406 FPS,
lookup 7–8 -> 0.13 ms. Off2 also slows in unrelated timing groups; do not claim
the raw +41% pair as the optimisation gain. Final 64 MiB pairs +8.53%/+5.21%,
lookup ~10.4 -> 0.13 ms, draws ~405/frame. Enabled movement/key release verified
after both budgets in both game runs. Both observations/teardowns/finalizers
complete with exit zero and display cleanup; temporary markers are removed.
GPU packed cache was enabled throughout
comparisons; 128 MiB textures remain an explicit optional test configuration.

30 FPS in the established shadPS4 scene is an active mission and is not met.
Next major work: safe independent frame/resource and presentation ownership
for overlap (see PERFORMANCE_30FPS.md), plus remaining draw/packing costs.
Repeated texture construction remains costly under 64 MiB pressure; 128 MiB
and GPU-cache policies must be retained explicitly when comparing the target.
No physical PS4 test or new PKG.

## 2026-11-08: typed GL dispatch cache enabled; 30 FPS gate still unmet

[Measurements and exact artifacts](ports/orbis/graphics/DISPATCH_CACHE.md).
[30 FPS budget and overlap prerequisites](ports/orbis/graphics/PERFORMANCE_30FPS.md).
The cache retains only fixed typed function addresses, with atomic publication.
GL state/results/context selection, API checks and pending-resource guards still
execute each call. Default is now on; /data/cordial-dispatch-cache-disable under
frame profiling restores uncached dispatch at a frame boundary.

Initial game run-najrypig complete 45-second off/on/off/on at 10 Hz gives
10.971/12.510/11.129/12.209 FPS (+14.03%/+9.70%). Final default-on artifact
run-8vbv_r_6 gives 10.485/12.090/10.663/12.107 FPS, with 427.80–427.83 draws/frame.
Final paired gains +15.31%/+13.54%; resolution count ~19,318/frame -> zero.
Final other API time ~9.7–9.9 -> 0.82 ms/frame. Both runs verify enabled world
movement and automatic key release outside measurement windows. Both games
complete observation/teardown/finalizers with exit zero and display cleanup;
all temporary profile/cache markers are removed.

91 host tests pass. Native Vulkan run-linyr10l and final run-4xcugrym pass full
GPU fixtures, mutable-error/context/ABI/pixel checks and cleanup. Client/integer
Orbis targets build; no broader all-target success is claimed.
Separate post-movement detail sample: 570 accepted frames, texture frame lookup
6.172 ms, uniform source preparation 5.117 ms, generic conversion 3.128 ms.
Nested timings overlap. Next: repeated texture lookup/source preparation, with
full invalidation tests and controls; older lookup hints alone showed no FPS
gain. Then safe independent frame resources and presentation ownership.
About 30 FPS in shadPS4 is required before a physical PS4 test; current ~12 FPS
does not meet it. No new PKG or console performance claim.

## 2026-11-08: guarded async GL fences tested; wait moves to presentation

[Implementation, exact artifacts and evidence](ports/orbis/graphics/ASYNC_SYNC.md).
Opt-in `/data/cordial-async-sync` uses submission identities for pending GL
tokens. Default remains synchronous. All diagnostic entries except sync/GetError
wait before resource use/mutation; 31 legacy/alias entries now have wrappers.
Any raw procedure issuance disables the creation policy. Old tokens retain
semantics after mode-off, and token deletion does not retire GPU resources.

91 host tests pass; native Vulkan run-atev39sv/run-wsyerp29 pass token/status/
error/deletion/pixel checks, with normal emulator/display cleanup.
Game run-7g8b7seq has a short partial pair; run-bgv1va5p completes three
25-second off/on/off windows at 10 Hz: 11.483/11.419/11.410 FPS. Final on
window is cut off by the normal observation deadline and excluded. Do not call
this a completed two-pair FPS benchmark.
Sync time 17.119->0.162->16.567 ms/frame; present 12.160->28.639->12.256.
Fence wait remains ~16–17 ms. On creates one async fence/frame, zero API guards.
The wait is at presentation, so widening the API guard exemptions is not the
next measured target. No FPS gain established; keep the mode off by default.
Both games finish normal observation/teardown/finalizers and display cleanup.
Markers removed; no successful async-on world movement capture (deadline).
Next: separate frame command/resource ownership and presentation completion
if pursuing CPU/GPU overlap. No new PKG or physical PS4 result.

## 2026-11-08: pending-submit lifetime foundation, not enabled for Roblox

[Code contract, tests and exact artifacts](ports/orbis/graphics/PENDING_SUBMISSION.md).
Frame owner state 3 retains a submitted command buffer and snapshots. Internal
SubmitPending is idempotent; Wait preserves ownership on poll timeout. Resume,
present, readback and teardown establish completion before reuse/release.
Legacy synchronous Submit retains explicit completed-recording replay.
Production GL sync tokens remain synchronous; multiple in-flight frames and
resource mutation during pending work are not enabled. No FPS gain claimed.

90 host tests pass, including deterministic timeout/device-failure/reuse tests.
Native Vulkan runs run-9z91m55l/run-28phjq4_ pass and both actually observe a
zero-timeout pending result with two snapshots before pixel validation. Final
review adds a wrong-context guard before waiting; its focused host test passes.
Client/integer targets build. Game run-tpwsg8hg uses the initial candidate before
that final guard; world and movement/key release verified, no FPS comparison.
Final native Vulkan run-xuaatpz5 passes with the guard. Game observation,
activity teardown/finalizers and all display cleanups complete; exits zero.
Next: GL fence submission identities plus resource mutation/deletion auditing,
then opt-in same-process overlap measurements. No new PKG or physical PS4 test.

## 2026-11-07: GL wall time partitioned; synchronous fence creation identified

[Implementation, measurements and next target](ports/orbis/graphics/API_TIMING_GROUPS.md).
Generated diagnostic wrappers now partition existing API intervals without
extra clock reads. Deterministic clock/count test and all 89 host tests pass;
client/integer targets build and native Vulkan run-cmb70dyt passes. The broad
Orbis all-target build still fails FSELF creation for gl_probe/egl_probe on
cordial_guest_errno; do not report that build as passing.

Horse Trials run-lipwiufb timed/count-only/timed windows: 11.935/11.980/12.040
FPS at 10 Hz input. Partition sums match every accepted record. Timed repeats
show draw APIs 31.20/31.13 ms, sync 16.90/16.46 ms, other 9.83/9.75 ms/frame.
These are inclusive wall times, not pure CPU costs or a new speedup.
Afterwards, bounded trace names identify glFenceSync/ClientWaitSync/DeleteSync;
fence creation synchronously finishes commands. Next: genuine pending fences
and safe resource retirement, with zero-timeout/status validation. Never simply
remove the completion wait. Diagnostic proc-name dispatch is a secondary target.
World/movement and automatic key release verified; all added markers removed.
Game observation, activity teardown, guest finalizers and display cleanup
complete with emulator exit zero.
No proprietary changes, new PKG, or physical PS4 evidence.

## 2026-11-07: 64 KiB clean batching measured, remains opt-in

[Patch, safety tests and seven-window comparison](ports/orbis/emulator/BUFFER_FAULT_WIDE.md).
64 KiB improves retained-mode FPS by 5.48%/4.38% over 16 KiB, reduces handled
writes ~75%, and holds prepared buffer uploads near 11 MB/frame. Standard
transient controls are 11.571–11.967 FPS versus 12.000–12.060 at 64 KiB: no
robust default-mode gain established. Defaults remain unchanged.
Component guards and native Vulkan validation pass at both widths
(run-4f47kwam at 64 KiB, run-mrbrq0tw at 16 KiB).
Game run-ygku1mdg finishes normally with finalizers and display cleanup.
All added game/host markers removed. Stationary world verified; fresh 64 KiB
movement is still outstanding. No new PKG or physical-console result.
Next: remaining command/GL CPU costs with standard transient uploads.

## 2026-11-07: guarded buffer fault batching improves retained mode, opt-in

Added a separate emulator candidate batching clean-buffer invalidations into
16 KiB under the existing region lock. GPU-dirty neighbours refuse expansion;
exact dirty-source readback and exact texture invalidation remain unchanged.
[Patch, component guard tests and measured results](ports/orbis/emulator/BUFFER_FAULT_BATCH.md).

Same-process retained off/on/off/on: 8.889/10.326/8.931/10.227 FPS (+16.17%/+14.51%).
Handled writes fall ~2,400->610/frame; uniform copying falls ~8.2->3.2 ms/frame.
However transient controls achieve 10.596/11.007 FPS. Keep both retention and
batching opt-in; no improvement over current defaults or physical PS4 claim.

Real MemoryTracker/RegionManager/PageManager component tests cover clean batching,
GPU-dirty neighbours (including disabled readbacks), exact flush routing, boundary
and larger requests, independent watchers and readonly holes. Enabled native
Vulkan runs pass with batching on (run-dq6d2em9) and off (run-jdejubh2).
All emulator/display runs exit 0 and clean up; game teardown/finalizers complete.
Fresh movement with batching/retention on and key release
verified; all diagnostic/cache/host markers removed. No new PKG.
Next: consider a larger clean-buffer batch while measuring extra upload traffic.

## 2026-11-07: retained-upload penalty attributed to write-watch faults

Added an opt-in Linux emulator diagnostic, with signal-safe clock reads and
lock-free counters; protection, clipping and GPU writeback rules are unchanged.
[Patch, checks, artifacts and matched-frame results](ports/orbis/emulator/PAGE_WATCH_TIMING.md).

First game run has transient/retained/transient controls, then its normal
480-second limit interrupts the last phase (excluded). A fresh run completes
both pairs: 11.645/9.121 and 11.203/9.154 FPS. Retention increases handled writes
from ~0/frame to 2,422/2,405 per frame and inclusive write-handler time to
15.28/15.39 ms. Protection-call time is ~12.93/13.07 ms, overlapping handler
work; it must not be added. Zero read-handler calls in accepted host intervals.
The current transient mode already avoids most of this penalty; no new FPS gain.

Helper signal tests and actual PageManager readonly-hole tests pass with timing
off/on; native Vulkan passes with timing on (run-ooyn_mrl) and off
(run-gghj4f9g, zero PAGE_WATCH records). Baseline emulator binary
is preserved. Repeat world/movement and key release verified; markers removed.
All four emulator/display runs exit 0 with cleanup; both game sessions finalise.
No PKG or physical PS4 test. Next: a guarded buffer-only batching experiment;
global widening would also invalidate neighbouring texture images.

## 2026-11-07: uniform cost split and page-retention regression confirmed

Added opt-in `/data/cordial-profile-uniform-detail`, eight phases covering
preflight, sampler sources, layout, packing, descriptor writes/bind, reservation
and copying. Default off; no extra clocks when disabled. Corrected the previous
17.7 ms claim: that was inclusive uniforms, including texture work.
[Full methods, tables and hashes](ports/orbis/graphics/UNIFORM_UPLOAD.md#uniform-detail-profiling-2026-11-07).

Two diagnostic revisions pass native Vulkan validation and 88 host tests;
Rust release and 1,885 serial tests (38 ignored) pass for the first revision.
Repeated final-build windows locate ~1.1 ms in uniform reservation and ~1.56 ms
in copying. The compiler already removes the apparent temporary snapshot copy.

Then tested existing upload-page retention on the GPU display in the same run:
transient/retained/transient/retained FPS 11.087/8.992/11.126/9.137. Retention
saves ~0.49 ms reservation but raises copying ~1.55->8.0 ms; default stays
transient. No new FPS optimisation claimed. Fresh movement and release verified
in both game runs; markers removed. No PKG or physical PS4 result.
All four emulator/display runs exit 0 with cleanup; both games finish teardown
and guest finalizers. Next: attribute emulator tracked-write cost before altering
reuse or protection.

## 2026-11-07: typed vertex conversion saves CPU time, opt-in only

Added `/data/cordial-pack-typed` (default off), moving format dispatch outside
the vertex loop while retaining reference rounding and unaligned access.
Two completed game pairs reduce conversion by 0.886/0.937 ms (28-30%), but
FPS changes -2.38%/+0.68%; no repeated overall gain. A third control completed,
then the normal 600-second observation limit interrupted its enabled partner.
[Full evidence and exclusions](ports/orbis/graphics/VERTEX_CONVERSION.md#typed-attribute-dispatch-candidate-2026-11-07).

Native Vulkan validation, 88 host tests, Rust release and 1,885 serial tests
pass (38 ignored). Emulator/display cleanup and game finalizers verified.
Fresh world capture verified; post-measurement movement remains untested.
No new PKG or physical PS4 result. Correction: ~17.6-17.8 ms/frame is the inclusive uniforms phase, including
texture work; it is not uniform upload alone (~3.5 ms in these windows).
Next: split the remaining costs; preserve shader values and completion gates.

## 2026-11-06: normalized byte vertex conversion enabled after repeated small gain

Added detailed execute phases. Two windows identify generic conversion
3.634/3.680 ms, prefix zeroing 1.579/1.583 ms, exact copying 1.192/1.198 ms,
and no constant attributes. Then implemented a bit-identical 1 KiB UNORM8
lookup table for eligible non-instanced float inputs. Final default is on;
`/data/cordial-pack-unorm8-disable` restores scalar division during profiling.
[Method, exact artifacts and limitations](ports/orbis/graphics/VERTEX_CONVERSION.md).

Game run-3vq1lx2z, off/on/off/on at 45 seconds and 10 Hz input:
11.568/11.721/11.501/11.683 presentations/s; weighted +1.45% observed.
Conversion saves 0.202/0.180 ms. This is a small repeated gain in this scene,
not a general or physical PS4 FPS guarantee. All 256 input values and widths
1-4 compare bit-for-bit; candidate and final-default native Vulkan validation
pass, plus 88 host tests, Rust release and 1,885 serial tests (38 ignored).

Next larger targets: remaining generic conversions (~3.4 ms) and prefix zeroing
(~1.2-1.6 ms). Keep instance rows, original vertex IDs and immutable GPU data
correct. Fresh movement/release verified. No new PKG or physical test.
Both measured runs complete teardown/finalizers; emulator/compositor exit 0
and cleanup verified, including final-default native validation.

## 2026-11-06: completed GPU vertex allocations can be reused, opt-in only

Added `/data/cordial-gpu-packed-recycle`, default off. Exact-size invalid GPU
entries may be refilled only after the existing completion gate clears `used`.
The retained pool shares the existing 64 MiB/512-slot cap; disable/full cleanup
and optional-allocation fallback remain intact. Native run-cao257xo verifies
queued pixels, no early/different-size reuse, completion reuse, cleanup and
budget exhaustion. All 88 host tests, Rust release and 1,885 serial tests pass.

Game run-cyprhwon measures three same-process off/on pairs, 45 seconds each
with 10 Hz input (third pair after movement, separate fixed view). GPU-cache
cost drops 1.821->1.566, 1.732->1.005 and 1.806->1.102 ms/frame. FPS changes
-7.48%/+1.63%/+0.05%; no repeated FPS win. Retain opt-in, not default.
No fallback increases; accepted cache peak 57.322 MiB. [Full results and artifact](ports/orbis/graphics/UPLOAD_PERFORMANCE.md).

Next larger target: actual packing/conversion, still about 5.5-6.1 ms/frame.
Keep completion gates and measure repeated same-process controls. Fresh movement
and release verified; diagnostic/cache markers removed. No new PKG/physical test.
Teardown/finalizers complete, emulator/compositor exit 0, cleanup verified.

## 2026-11-06: pack time split identifies actual packing and GPU cache costs

Added opt-in `/data/cordial-profile-pack-detail` with frame policy and five
child phases. Native Vulkan validation run-whnr0gha passes, plus 88 host tests,
Rust release and 1,885 serial Rust tests (38 ignored). Rendering/cache policy
unchanged; no new clocks by default. [Definitions and evidence](ports/orbis/graphics/UPLOAD_PERFORMANCE.md).

Horse Trials run-wz928jvl, same-process off/on/off/on, four 45-second windows at
10 Hz input: 11.434/11.456/11.414/11.280 presentations/s. Detail repeats show
6.100/6.125 ms actual packing, 3.825/3.717 ms GPU-cache callback,
1.689/1.404 ms allocation/eviction, 0.392/0.389 ms CPU lookup, zero cached CPU
copy calls. Do not present diagnostic clocks as an FPS improvement.

Next: actual conversion work or retired GPU-cache allocation reuse, preserving
immutable queued buffers. CPU lookup is lower priority. GPU callback combines
hits with miss allocation/upload; split further before attributing its cost.
Fresh world/movement and release verified; loading showed a slow-connection
warning. Diagnostic/cache markers removed; no new PKG or physical PS4 result.
Teardown/finalizers complete, emulator/compositor exit 0, cleanup verified.

## 2026-11-06: contiguous vertex-copy candidate rejected

A bulk copy for already-interleaved exact vertex layouts passes native graphics
validation (run-12w699gt), 88 host tests, Rust release and 1,885 serial tests
(38 ignored). Game run-jskea637 uses off/on/off/on, four 45-second windows with
10 Hz input. FPS: 10.447/11.002/11.011/11.002. The fast-path byte counter is zero
in every window, so this measured view cannot benefit. Candidate discarded;
all five source/fixture files restored to a1cdef5 and baseline artifacts rebuilt.
Game teardown/finalizers complete, emulator/compositor exit 0 and cleanup verified.
Local patch and candidate ELF retained. [Method and hashes](ports/orbis/graphics/UPLOAD_PERFORMANCE.md).

Next: split pack time into cache lookup, actual packing/conversion and cached
copy costs before selecting another fast path. Preserve immutable snapshots,
input controls and same-process GPU-display comparisons. Fresh world/movement
capture and key release verified. No PKG or physical-console performance claim.

## 2026-11-06: full GPU-display lookup A/B has no repeated FPS gain

Run-r4o7ki4d, Horse Trials: Eventing: four 45-second/450-event windows with
scan/hints/scan/hints give 11.751/11.861/12.042/11.926 presentations/s.
Weighted scan/hints: 11.89478/11.89223. Lookup CPU cost improves
2.279 -> 0.922 ms/frame, but FPS does not; keep hints opt-in. No source or
package change. [Method, artifacts and excluded attempts](ports/orbis/graphics/UPLOAD_PERFORMANCE.md).

Next CPU target: vertex packing (about 11-12 ms/frame in this run). Preserve
snapshot lifetimes and use the GPU display with same-process controls and 10 Hz
input. Do not repeat texture lookup toggles expecting an established FPS win.
EQuest setup exposed a separate texture-record exhaustion/OutOfMemoryGraphics
failure with hints off; log retained in run-kmxrqrsc. The old baseline world is
Horse Trials: Eventing, not Strideway. Fresh movement and release verified.
Temporary cache/policy markers removed; unrelated emulator untouched.
Measured run completes teardown/finalizers, emulator/compositor exit 0 and cleanup.

## 2026-11-06: direct uniform upload investigated and rejected

Two candidate implementations pass native Vulkan validation, all 88 host tests
and Rust release/1,885 serial tests (38 ignored), but same-process GPU-display
A/B windows do not establish a repeated FPS gain. V1 is -0.7%; V2 pairs are
+0.36%/+4.93% with drifting draw counts. Upload-only timing hides moved work.
All candidate source/fixture changes are restored to 6934b48 and baseline
artifacts rebuilt. Local patches and measured ELFs preserve both experiments.
[Measurements and exact artifacts](ports/orbis/graphics/UNIFORM_UPLOAD.md).

Next: longer same-process texture lookup scan/hint/scan/hint test on the GPU
display. A short single 15-second pair gives 12.145/12.482 FPS and lookup
5.512/0.881 ms, but the observation ends before the repeat. This is a lead,
not an accepted improvement. Keep lookup hints opt-in. Reserve enough runtime
for all four 45-second windows plus setup; retain 10 Hz input and cache policy.
Both game runs finish normally and owned displays are cleaned up. Unrelated
emulator untouched; diagnostic markers removed. No new PKG or physical test.

## 2026-11-06: GPU-backed isolated display removes host presentation bottleneck

Added ports/orbis/run-gpu-display.py: owned headless sway/Xwayland on the GPU,
1280x720 at 60 Hz, verified before launching run-emulator.py --visible. It
isolates compositor D-Bus/XDG state, forwards interruptions to the runner,
cleans up its compositor and checks closed display sockets. Xvfb remains the
ordinary runner default. [Usage and evidence](ports/orbis/graphics/GPU_DISPLAY.md).

Fresh Xvfb run-tmjgbkx4: 8.108/8.436 FPS. GPU run-7bh14zvo: 12.123/12.076 FPS.
Each has two 45-second/450-event windows, both caches on, lookup hints off,
FIFO and guest vblank 60 Hz. Emulator, eboot, library and staged-data hashes
match. Weighted rate is 8.269 -> 12.099/s (+46.3% observed). Host Vulkan present
falls 24.377 -> 0.188 ms; guest present 33.427 -> 8.578 ms. All 1,710 accepted
frames correlate with zero trace/status errors. Draw counts vary 424-434/frame:
this is a sequential live-world comparison, not a deterministic replay. No
physical PS4 gain, PKG or guest synchronization change is implied.

Native GPU run-i5osdbj7 passes the full graphics suite with Vulkan validation.
Wrapper checks cover success, exit-7 propagation, invalid render-node refusal
and SIGTERM/child/compositor cleanup. All 88 host tests, Rust release and 1,885
serial Rust tests pass (38 ignored). Guest and actual compositor captures show
world/UI and W movement with release acknowledged. Both game runs complete
teardown/finalizers, emulator exit 0 and cleanup. GPU wrapper exits 0 and closes
its sockets. Cache markers and all owned diagnostic displays are cleaned up;
unrelated emulator untouched. Residual runtime files are retained as reported.

Next: use this GPU display route for same-process CPU optimisation controls.
Current GPU baseline has about 10.9 ms/frame uniforms, 8.7 ms vertex packing
and 62.5 ms total GL wall time (nested categories overlap). Keep GPU lifetime
and synchronization rules. Do not compare new GPU timings to old Xvfb controls.

## 2026-11-06: submit-mutex ruled out in measured presentation waits

The optional shad patch now separates submit-mutex acquisition, swapchain
presentation, the Vulkan present call itself, recreation and unlock. Original
calls, locking and guest synchronization are unchanged. Final binary:
build/emulator-fd-build/shadps4-videoout-split; hashes in
ports/orbis/emulator-videoout-timing.json. Patch forward/reverse checks pass
against the five hashed base files. Previous binaries remain available.

Repeat run-ig8xf27_: two 45-second windows with 10 Hz input, both optional
caches enabled and lookup hints off, yield 6.681/6.559 FPS. All 540 accepted
flips correlate. Vulkan present costs 38.941/39.141 ms/frame, while mutex
acquisition is 0.274/0.241 microseconds (maximum 1 microsecond). Host queue
waiting adds 8.530/8.487 ms. No FPS improvement is claimed. The older 8.1 FPS
run is not an A/B control. Slow-connection warning observed; cause not tested.

Initial run-uf0cuu3i has one valid 45-second window with the same conclusion;
its shorter observation ended during the second window, which is discarded.
Native run-9a1jdq2v passes Vulkan validation and the full graphics suite. All
88 host tests, Rust release and 1,885 serial Rust tests pass (38 ignored).
Fresh repeat-run captures confirm W movement and key release. The repeat
completes Activity teardown and guest finalizers; the harness observes completion
and cleans up the remaining emulator (host exit -15, cleanup_complete=true).
No diagnostic emulator remains; the unrelated emulator is untouched. Cache markers
removed. No production Cordial code, PKG or physical-console result changed.

Next: compare the isolated host display routes with guest pacing/workload held
fixed. The measured cost is inside Vulkan present, but Xvfb alone is not yet
proven responsible. Keep guest fences and queue synchronization intact.
[Full timing evidence](ports/orbis/graphics/PRESENTATION_TIMING.md).

## 2026-11-06: presentation boundaries correlated; no synchronization change

Added profile-only native flip/event timing, fence readiness counters and an
optional separate shad timing patch. Two 45-second game windows at 10 Hz input
in run-c_99rpz_ repeat at 8.104/8.084 FPS. QueuePresent costs 33.453/33.524 ms:
8.46/8.29 ms waiting for host presentation and 24.80/25.04 ms in the presenter.
The lock plus Vulkan-present section accounts for 24.57/24.81 ms. Flip call,
PrepareFrame and guest wakeup are small. Fence wait is 16.78/16.32 ms; this is
not a hardware GPU timer. All 630 accepted frames correlate by flip argument.
No FPS improvement or physical-console result is claimed. Original waits and
production defaults remain unchanged; no PKG rebuilt.

Next: split the host submit-mutex wait from vkQueuePresentKHR before selecting
a synchronization optimization. Raising synthetic vblank is not a game fix.
Details, native controls, hashes and caveats:
[Presentation timing](ports/orbis/graphics/PRESENTATION_TIMING.md).

Native Vulkan-validation fixtures, all 88 host tests, Rust release and 1,885
serial tests pass (38 ignored). Final game run exits 0 with cleanup_complete;
fresh W captures confirm movement and release. Diagnostic markers removed;
unrelated emulator untouched. Preserved baseline: shadps4-interval-visit;
new isolated diagnostic binary: shadps4-videoout-stages (under build/emulator-fd-build).

## 2026-11-06: texture lookup hints measured; keep opt-in

Added separate persistent/frame lookup timings and a 2 KiB validated index
hint table. Full existing keys, bounds, persistent-owner priority and use
epochs remain authoritative. Collisions, retirement, key changes and reused
slots fall back to the original search. No GPU resources are owned by hints.

Game run-b8yahrvs: scan/hints/scan/hints, four 45-second windows with 10 Hz
input and both optional caches on, gives 8.412/8.293/8.194/8.013 presentations/s.
Lookup cost repeats at 3.65-3.68 -> 1.20-1.29 ms/frame; most savings are in
current-frame searches (about 2.7 -> 0.3 ms). Frame fallback probes fall from
936,000-978,000 to 55,000-62,000/frame. Aggregate FPS instead falls 8.307 ->
8.144 (-2%); draws vary 428-435/frame and other phases vary. Do not advertise
a frame-rate gain or compare against the older 7.5-7.8 ms baseline.

Default remains full scan. During profiling, `/data/cordial-texture-lookup-hints`
opts in; `/data/cordial-texture-lookup-scan` overrides it for A/B controls. The
measured ELF build/texture-lookup-client.elf predates this opt-in default;
lookup code is unchanged. Raw windows/summary are build/texture-lookup-*.json.
The 600-second game run completes normal activity teardown, guest finalizers,
exit 0 and cleanup. Fresh W input/capture confirms movement; key release is
acknowledged. No PKG or physical-console result.

Native run-jx3s38ny passes Vulkan validation, full-key/collision/stale-index
fixtures, both cache pressure policies, pixel checks, eviction and reload.
88 host tests and Rust release/1,885 serial tests pass (38 ignored).
Final opt-in native run-4rzecquq also passes full Vulkan validation, asserts
the initial scan default and exercises hints throughout the graphics suite.
Final ELF: build/texture-lookup-opt-in-client.elf. All diagnostic processes
have exited; the unrelated emulator remains untouched.

## 2026-11-06: avoid unrelated packed-vertex cache scans

Buffer objects now count their enabled attribute references in live packed
CPU cache entries. Zero-reference writes skip invalidation scans; referenced
objects keep the original scan and GPU retirement. Counts follow stable
objects across deletion/name reuse, duplicate attributes and cache eviction.
The profile-only marker `/data/cordial-pack-invalidation-scan` restores the
full scan without changing bookkeeping. Default is skip-unrelated.

Native run-51gqvbt0 passes full Vulkan-validation graphics tests, including
both policies with byte comparisons, unrelated uniform writes, duplicate
attributes, mutation, VAO-retained deleted objects, eviction and zero-reference
cleanup. Existing queued GPU-pixel tests also pass. 88 host CTests and Rust
release/1,885 serial workspace tests pass (38 ignored). Exact candidate is
build/invalidation-client.elf.

Game run-egbfd18n compares scan/skip/scan/skip in four 45-second windows
with 10 Hz input, both optional caches on, full API timing and retained map
staging. Rates: 8.067/8.217/8.127/8.153 presentations/s. Aggregate 8.096 ->
8.183 (+1.1%) is a small difference, not a substantial FPS result. Invalidation
cost clearly repeats at 5.682 -> 1.537 ms/frame; unmap 6.196 -> 2.049 ms
(overlapping timings). Full scans fall from 256 to about 1/frame. Fresh
W-input capture confirms movement after optional cache markers are removed.
Raw/summary files are build/invalidation-*.json. The 600-second observation,
activity teardown and guest finalizers complete with emulator exit 0 and cleanup.
No diagnostic emulator remains. No new PKG or physical test.

Next target: texture snapshot lookup, 7.5-7.8 ms/frame in this run. The
18-19 ms uniform scope includes texture work; actual uniform upload is
2.9-3.0 ms/frame. Check persistent-cache and current-frame search costs
separately, keeping revision/sampler keys and GPU ownership authoritative.

## 2026-11-06: buffer-map allocation cost and negative controls

Next performance candidate retains idle CPU mapping staging, with eight slots,
a 1 MiB block limit and 4 MiB requested-capacity budget (allocator rounding is
additional). Active maps and GPU snapshots never share pooled storage. Default
retention is on; `/data/cordial-map-staging-transient` restores the old policy
during profiling and drains idle blocks. Bounds, copy-in, explicit flush and
writeback semantics are unchanged. Native run-m65a9f1c passes full graphics/
Vulkan validation including both policies, concurrent maps, GPU readbacks,
reinitialization/deletion and direct-memory cleanup. 88 host tests and Rust
release/1,885 serial tests pass (38 ignored).

Object-name hint caching was tested and reverted: lookup probes disappeared,
but 7.714/8.014/8.057/7.772 FPS did not repeat a benefit. Its local patch and
ELF remain under build/object-lookup-*. The API clock-overhead control likewise
showed no large repeatable improvement (8.049/7.819/7.837/8.211). Keep its
profiling marker for future diagnosis; api_timing=0 makes gl_us unmeasured,
not free. Full API timing remains the default. See UPLOAD_PERFORMANCE.md for
the protocols and raw artifact paths.

Steady-state run-2p2jd1rg: transient/retained/transient/retained, four 45-second
10 Hz input windows, give 8.348/8.534/8.204/8.434 presentations/s with both
optional caches enabled and full API timing. Aggregate 8.279 -> 8.484 (+2.5%);
map+unmap 12.385 -> 7.335 ms/frame. Roughly 257-260 allocations/frame become
0.45-1; retained capacity is 896,000 bytes. This is a small measured gain, not
a large FPS breakthrough. The 480-second run completes normal finalizers and
exit 0, and the earlier 600-second run confirms W movement and cleanup.
No intermittent crash occurred in either run. Default texture/GPU cache settings
remain 64 MiB/off. Exact ELF is build/map-staging-client.elf; raw windows and
summary are build/map-staging-*.json. All diagnostic processes have exited.
Next investigate uniform preparation (~13 ms/frame) and remaining unmap/cache
invalidation (~5.6 ms/frame). Host presentation scheduling contributes to
~33 ms queue-present cost; do not equate that with PS4 GPU time. Original PKG
and physical-console status are unchanged.

## 2026-11-06: 3D framebuffer layer compatibility

Implemented the supported glFramebufferTextureLayer path for existing immutable
normalized 3D colour textures. Read/draw bindings, mip/layer queries, rectangular
slices, four mip levels, GPU-to-parent writeback, CPU updates and feedback refusal
are covered. Unsupported arrays/depth layers stay unsupported. Native
run-g056v2q6 passes the full graphics fixture with Vulkan validation and cleanup;
88 host tests and Rust release/1,885 serial workspace tests pass (38 ignored).
Details and public spec reference: ports/orbis/graphics/CUBE_VOLUME_TEXTURES.md.

The earlier null-call arguments motivated this work, but the callee identity
remains inferred. Do not call the intermittent crash fixed solely because a new
launch succeeds. Candidate is build/volume-layer-client.elf. Current cache
defaults remain 64 MiB/GPU mirror off. The practical first performance target is
30 FPS (33.3 ms/frame); 60 FPS would require 16.7 ms/frame. These are development
targets, not physical-console predictions. Last controlled cache result was
about 8 FPS with both opt-in caches, roughly 125 ms/frame.


Game run-s7bm30rc reaches the world and completes the 360-second observation,
activity teardown and guest finalizers with emulator exit 0 and cleanup. Core
lookup is now available/traced; no actual layer call appears in the bounded
trace, which reaches its cap after both explicit rearms. Therefore this run
does not prove the earlier faulting path was exercised or the crash fixed.
With both optional caches enabled, a 45-second/450-event window measures
7.799 presentations/s at about 427 draws/frame (330 accepted frames, no capture
windows). This is a continuity check, not an isolated before/after performance
comparison for the layer change. A fresh W press/release moves the character;
markers are removed afterward. No test emulator remains and the unrelated
emulator is untouched. Original PKG and physical-console status are unchanged.
Artifacts: build/volume-layer-client.elf, build/volume-layer-world-phase.json,
build/volume-layer-world-summary.json and private frame-split-volume-layer-*.png.

## 2026-11-06: measured texture-cache capacity bottleneck

Optional `/data/cordial-texture-cache-128` now selects 128 MiB during profiling;
default remains 64 MiB and the compact marker still wins at 32 MiB. Admission
and GPU lifetime rules are unchanged. New cumulative rejected-byte counters
separate byte-budget pressure from slot pressure. They count attempts, not
unique texture bytes or total upload traffic.

Native run-9pom3wyy passes Vulkan-validation fixtures, including retention of a
66 MiB working set and safe 128-to-64 MiB trimming with pixel/reload checks.
88 host tests, Rust release, and 1,885 serial workspace tests pass (38 ignored).

First game run-qodpktwy crashes before either optional cache is enabled.
Null PC/caller 0x203d099e2 match the earlier transition failure. Registers match
the glFramebufferTextureLayer argument shape and startup lookup reports that
API unavailable. This is a hypothesis, not proven callee identity or a fix.
The next compatibility task is real 3D framebuffer layer support, including
read/draw binding, rectangular mip offsets, synchronization and pixel/lifetime
tests. Do not paper over the gap with a success stub. Local private core stack
and register evidence is in build/texture128-crash-{stack,registers}.log.

Unchanged retry run-bt15f951 reaches the world. Same-process 64/128/64/128 MiB
windows with 10 Hz input yield 5.329/7.989/5.450/8.038 presentations/s: paired
improvements of 49.9% and 47.5%. Texture cost drops 36.3-38.9 -> 6.8 ms/frame;
about 37 MiB/frame of rejected admission attempts drops to zero. GPU vertex
cache stays ON throughout these comparisons; no isolated GPU-off claim.
Fresh W input moves the character with 128 MiB enabled and after restoring
64 MiB/GPU-off. The earlier crash remains open, so no default promotion yet.
See ports/orbis/graphics/UPLOAD_PERFORMANCE.md for full controls/limitations.
Raw measurements and exact candidate remain under build/texture128-*.
The retry completes all 480 seconds, activity teardown and guest finalizers;
runner cleanup then terminates the emulator (-15), without forced cleanup.
No diagnostic emulator from these runs remains active.
Original 0.01 PKG is unchanged; physical PS4 tests remain outstanding.

## 2026-11-05: frame-cost attribution and descriptor replacement

Implemented the planning step below and fixed a measured cache problem.
Frame timing now separates actual queue-present from submission/fence waits
and retirement. In run-zjwlvliw, GPU-enabled queue-present costs 47.29 ms/frame,
frame fence wait 30.06 ms, textures 41.08 ms and retirement 18.06 ms. No submit
occurs inside present: the frame was already submitted. Do not add nested
phases or interpret wall-time fence waits as GPU execution time.

The full 512-entry descriptor cache retained inactive menu layouts and dropped
new completed game layouts: 66.73 misses/evictions per frame and 20.08 ms of
allocation/retirement. A diagnostic clear at unchanged capacity reduced that
to 0.151/0.153 ms in consecutive windows. The actual fix now replaces the
oldest completed cached entry at capacity; queued snapshots are never eligible.
Capacity and GPU lifetime rules are unchanged. Default is replacement;
`/data/cordial-descriptor-cache-keep-first` restores old policy during profiling.

Native run-zoi866o8 passes the complete Vulkan-validation fixture, including a
new three-layout/two-entry regression with changed-uniform pixel readbacks.
88 host tests and Rust release pass. Parallel Rust tests hit an existing PATH
mutation/Deno-spawn race; full serial workspace tests pass 1,885 with 38 ignored.
The earlier measurement-only native fixture run-4dab0nef also passes.

Game candidate run-035lx3_9, GPU cache ON throughout the first three periods:
old policy 4.571 presentations/s and 15.532 ms descriptor work; new policy
4.947 and 0.189 ms; repeat 5.098 and 0.213 ms. Old-to-new switch does not clear
the cache. Misses/frame fall 50.02 -> 0.00/0.10 at about 421 draws/frame.
Each window uses 45 seconds and 450 pointer moves; no captures/builds overlap
measurement. This is a one-way transition/repeat, not A/B/A/B. Final default
GPU-OFF period gives 3.955/s and 0.209 ms descriptor work; fresh W input shows
movement. GPU mirror remains opt-in, and the earlier null-call crash is open.

Detailed evidence and limitations: `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`.
Exact candidates/measurements: `build/frame-split-client.elf`,
`build/descriptor-replace-client.elf`, `build/descriptor-replace-summary.json`,
raw `build/frame-split-descriptor-*.json`, and the matching input harness.
Both game runs complete their observations (540/420 seconds), guest finalizers,
emulator exit 0 and cleanup. No diagnostic processes from this work remain.
Original 0.01 package unchanged; no physical PS4 performance claim.

## Performance work plan (2026-11-05, active)

Goal: improve visible game responsiveness while preserving immutable GPU input
lifetimes and a reproducible rollback. Current profiled world rate remains below
five presentations/s; this is not a physical PS4 result.

1. Split inclusive frame timings into acquire, acquire fence, command ending,
   queue submission, completion queries, present-time submission, actual queue
   presentation and existing resource retirement. Validate counts for normal
   presentation versus prior glFinish/readback. Measure in the same scene with
   10 Hz input, no captures/builds during windows, GPU mirror off/on controls.
2. Keep the initial null-call crash open. Preserve its core/stack and exact old
   binary control; inspect evidence before another repeated failed launch.
   No default promotion of the GPU mirror until stability is better bounded.
3. Choose a substantive change from exclusive costs: texture upload/reuse,
   retirement/allocation churn, or unnecessary synchronization. Frame waits are
   wall time, not GPU execution measurements. Do not remove fences or retire
   referenced memory based on a large counter alone. One behavioral experiment
   per comparison; reject gains that fail pixel/lifetime or movement checks.
4. Validate native Vulkan pixels/lifetimes, host tests and required Rust checks.
   Repeat same-process input-driven controls; capture movement afterward and
   complete normal shutdown. Record both failed and successful candidates.
5. Preserve original 0.01 PKG and prepare a separate stable PS4 candidate after
   these gates. Physical-console validation remains a separate step. External
   client data groundwork exists, but network updates still need authenticated
   manifests, content verification, atomic activation and rollback; native core
   updates require an explicit runtime/loader compatibility boundary.

Implemented: frame timing decomposition and oldest-completed descriptor
replacement. Native pixels/lifetimes and old-policy controls pass; live
before/after measurement is recorded above. No frame/flip
synchronization or resource-lifetime rules were changed.

Next optimization priorities from the measured costs:
- Blocking queue-present is about 47–60 ms/frame. Attribute emulator processing
  versus VSYNC/event waiting before designing asynchronous presentation. Any
  future overlap needs per-image completion/event tracking; do not simply
  remove the wait or reuse a displayed image.
- Textures remain about 40–49 ms/frame with roughly five builds and two budget
  rejections/frame in the observed scene. Measure active allocation sizes and
  admission/eviction behavior before changing the 64 MiB cache budget.
- GPU vertex caching reduces upload-page retirement to about 2.5 ms/frame;
  defer upload-page retention as a major optimization target.
- Keep the earlier menu/world null-call crash open. Subsequent successful
  transitions improve coverage but are not a root-cause fix.

## 2026-11-05: optional persistent GPU vertex copies

The next optimization is implemented and measured, but remains OFF by default.
With frame profiling, create `/data/cordial-gpu-packed-cache` to enable it;
remove that marker to restore per-draw GPU uploads. CPU caching stays on.
Immutable CPU entries have unique GPU identities, with a separate 512-slot,
64 MiB Vulkan allocation budget. Writes invalidate identities; queued GPU
storage survives until the existing completed-command retirement gate. Optional
allocation pressure falls back. Index/uniform snapshots retain their old path.

Native runs run-gjmpdjp6 and run-trgxu7w8 pass the full fixture with Vulkan
validation, cleanup and no VUID/threading findings. Tests cover cross-frame
reuse, mutation and CPU-cache clear after queuing draws, indexed/non-indexed
pixels, 64 MiB pressure/fallback, completed-entry eviction and final cleanup.
All 88 host tests, Rust release and 1,885 workspace tests pass (38 ignored).

Candidate repeat run-s5lr53fo, Horse Trials: Eventing, GPU off/on/off/on:
4.305/4.814/3.916/4.687 presentations/s, packing 25.50/12.49/25.70/12.77 ms/frame.
Each period is 45 seconds with 450 pointer moves; accepted non-readback windows
contain 150/180/120/150 frames. This is 50.3–51.0% less packing and observed
11.8–19.7% more profiled presentations against preceding off periods. Still
below five FPS. Fresh enabled captures and W input show movement. Full timing,
sampling-overhead caveats and counters are in `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`.

Stability limitation: initial run-ktbkg0he crashed on the menu/world transition
while GPU caching was OFF (PC 0, client caller return address 0x203d099e2,
emulator exit 133). Its private core backtrace is retained locally. Old-binary
control run-ibjfwf6s uses the exact run-71minayz eboot and reaches the world,
then completes 240 seconds/finalizers/cleanup. The unchanged candidate retry
reaches the world and completes the comparisons, but does not explain that
first crash. Do not promote this experiment to a default/hardware candidate yet.

Artifacts: `build/gpu-packed-client.elf`, `build/gpu-packed-summary.json`,
`build/gpu-packed-{off1,on1,off2,on2}.json`, `build/measure-gpu-packed.py`,
`build/gpu-packed-crash-evidence.json`, and fresh before/after movement captures.
Repeat run-s5lr53fo completes all 420 seconds, guest finalizers, emulator exit 0
and cleanup with the GPU cache enabled at shutdown. All diagnostic runs from
this change are stopped; the unrelated emulator instance is untouched.
The original 0.01 PS4 PKG remains untouched. Physical PS4 remains untested.
Next: isolate the transition crash and separate present/fence waits from
rendering; retain the same-process input controls when considering promotion.

## 2026-11-05: cached vertex packing enabled after repeated controls

External-client foundation was committed and pushed as `9cfb99b`.
The next change caches immutable CPU-packed vertex data: 512 entries, at most
64 MiB payloads, per-draw GPU copies/fences unchanged. The default is on;
`/data/cordial-packed-cache-disable` is the profiling rollback. Complete keys,
write invalidation, retained VAO object identity and allocation fallback are
covered by native byte/pixel fixtures. See `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`.

In Horse Trials: Eventing, same-process off/on/off/on (45 seconds, 10 Hz input)
gives 3.677/4.047/3.609/3.752 presentations/s; vertex packing
60.03/26.68/64.73/27.86 ms/frame. That is 55.6–57.0% less packing work and
an observed 4.0–10.0% overall gain, with varying texture/present costs.
Cache occupancy was 34,290,680 bytes. World/avatar captures and a W-key
movement check are retained. This is still roughly four FPS, not playability.

Comparison run-2t1nqd3j completed all 480 seconds, finalizers, exit 0 and cleanup.
Its executable used the opposite opt-in marker `cordial-packed-cache`; do not
use that old marker with the final build. The initial 64-entry candidate
(run-77hiwmkj) thrashed with zero hits and was rejected; artifacts are retained.

Final-default native run-gkpmn3i6 passes the full GPU fixture and Vulkan
validation, with cleanup and no VUID/threading errors found. Host 88 tests,
Rust release and 1,885 tests pass (38 ignored). Final-default client
run-71minayz restores Home, shows the game's avatar/menu, records cache=1 with
no cache markers, 33,467 hits and 45,407,296 retained bytes in the last window.
It completes 240 seconds and finalizers; runner termination -15 and cleanup.
An extra late 45-second input observer reached the shutdown boundary and is
excluded from timing claims. Use the completed four-period comparison above.

Exact candidates and logs are `build/packed-cache-*`; the source change does
not rebuild/replace the original 0.01 PS4 PKG. Physical PS4 remains untested.
Next substantial candidates: eliminate repeated GPU vertex uploads with correct
snapshot ownership, and separate present/fence waits from actual rendering.
No diagnostic emulator processes from these runs remain.

## 2026-11-05: external Roblox bundle foundation and fresh profile

Development client now selects one complete local client root before dlopen.
`/data/robdux-active-client` selects `/data/robdux/clients/<identifier>`;
absence keeps `/app0`. Invalid/partial selections fail explicitly. Library,
APK, extracted content/CA, bootstrap settings and engine identity share that
root. This is not a downloader, signature verifier or separate Cordial core.
See `ports/orbis/package/EXTERNAL_CLIENT.md` for the boundary and planned work.
The existing 0.01 physical-test PKG was not rebuilt or replaced.

Native and host builds pass, 88 host tests pass, Rust release and 1,885 tests
pass (38 ignored). Initial sandbox-only socket/ptrace failures disappear in
unrestricted runs; logs are `build/external-client-*`.

Empty-session external run-xyziomcb renders sign-in, completes its 120-second
observation and cleanup (runner terminates emulator with -15). Input SHA256
matches and absence from app0 verified in `build/external-client-data-proof.json`.
Packaged-path control run-h8fkoosg selects `/app0` with the same executable,
completes 20 seconds and cleanup (runner -15). The original 0.01 PKG SHA256
was checked again and is unchanged.
Saved-session external run-n5nqm2f6 reaches Home and Equisstride; a fresh frame
shows avatar, horse and world (`build/external-client-world.png`). It completes
300 seconds, finalizers and cleanup (runner -15), with 601 external file hashes
in its report. Bootstrap observation still reports flags_failed=1; rendering
is not full client correctness. No physical PS4 result. Session contents stay private and separate from bundles.

The input-driven 45-second sample has 450 moves, 150 accepted frames at 4.128
presentations/s; pack 56.45 ms/frame, textures 32.79, GPU wait 29.88 and present
66.09. Phases overlap. Another unrelated shadPS4 instance was running; workload
and concurrency differ from November 2, so this is neither a speedup nor a
regression comparison. Evidence: `build/external-client-performance.json` and
`build/external-client-phase.json`. Next optimization needs a matched workload
and an uncontended measurement, particularly for packing and presentation waits.

## 2026-11-02: First physical-PS4 package prepared, console test pending

User switched priority from emulator optimization to a hardware boot test and
said the console is off; prepare only, test this evening. Local self-contained
candidate `build/ps4-boot-candidate-0.01/Robdux-PS4-Boot-Test-0.01.pkg`, title
`RBDX00001`, version00.01, SHA256
`dcf9df91730cf262a3820cde13e3ec2d6a589674b3abb9b4dab03b82b217d0bd`.
522,518,528 bytes; extracted and verified618files. Includes generated icon,
local APK/library/assets, pad input and600-second observation; no desktop session.
Client now provisions CA bundle and session directory itself. Empty-profile
extracted-package emulator test reaches sign-in; no physical boot/install claim.
Build,87host tests,release and1885Rust tests pass (38ignored). No emulator changes.
Exact ELF/OELF/manifest/extraction proof stay beside PKG; preserve this artifact.
See `ports/orbis/package/README.md` for debugger/log collection and limitations.
This supersedes the earlier claim that no installable package has been built;
installation, physical compatibility and playability are still unverified.

# Cordial / RobduxPs4 — 2026-10-28

## Current state

Native Orbis bring-up lives in `ports/orbis/`. The real client ELF now loads in
shadPS4. A local diagnostic PKG is now prepared (see above), but physical boot,
installation and playability are unverified. The port has multiple standalone PS4 probes,
including an Android ELF loaded by Cordial's real Bionic loader in shadPS4.

Checkout: `/run/media/nichlas/Kingston1TB/RobduxPs4/cordial`.
Upstream: `https://github.com/luohoa97/cordial.git`.
Base: `cf8aa92fe0055e652ff0aa8dc01d146979d20d6b`, version `0.34.0`.
The complete recursive clone is present. The port is published separately to
`NichlasEk/RobduxPs4`; upstream Cordial history and submodules are retained. The enclosing Kingston1TB Git repo is unrelated
(`EutherScryer`), so run Git in **this** checkout, not its parent.

## 2026-11-02: fresh profile and 64 MiB immutable texture cache

A fresh input-driven baseline (run-u98etinu) gave 4.376/4.624 presentations/s,
texture work 39–42 ms/frame. Avatar and sky visible after startup settled.
Idle backoff remains enabled; the run completed finalizers, exit 0 and cleanup.

The texture cache was hitting 32 MiB with 5.2–5.5 budget rejects/frame. A
same-process 32/64/32/64 MiB comparison (run-mbzvebkb) gave
4.697/5.861/4.972/5.840 presentations/s and 35.56/16.92/37.63/17.09 ms texture
work. Each period had 45 seconds of 10 Hz pointer input. Draw counts similar;
this supports a live 17–25% gain, not a universal or physical performance claim.

Final default is 64 MiB; profiling marker `/data/cordial-texture-cache-compact`
restores 32 MiB. Shrink releases oldest owners only at completed-frame retirement.
128 slots, immutable snapshots, source/revision checks and GPU fences remain.
Upload-page retention is still off by default. The comparison binary used the
opposite `cordial-texture-cache-large` marker before promotion; do not use that
old marker with the final build. Details: `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`.

87 host tests pass; native run-384anr03 passes full GPU tests with validation,
including a 33 MiB working set, zero rebuilds on repeat and safe shrink/pixels.
Release and 1,885 Rust tests pass (38 ignored). Final-default native run-0uyijxtm
also passes full GPU tests/validation with cleanup and no VUID/threading reports;
87 host tests pass again. Final-default client run-pw0kfof9 verifies large=1
without markers: 240 frames at 5.755 presentations/s, texture 15.67 ms/frame,
cache 60.64 MiB. Both client runs completed observation/finalizers and cleanup
(comparison exit 0, final-default emulator terminated by runner with -15).
Fresh captures show avatar, sky and UI. Roughly 6 FPS is still not playable acceptance. The earlier
intermittent avatar and command-pool teardown issues are not claimed fixed.

## 2026-11-02: idle looper spin isolated during write-watch investigation

The Orbis looper now ports desktop Cordial's gated idle backoff: after 120
presentations and 64 empty zero-timeout polls, sleep 250 us before a real poll.
Wake/events/nonzero timeouts reset the streak. Default provider gate is off;
client heartbeat enables it after startup and disables it at teardown.
Private marker `/data/cordial-looper-spin` is the reversible old-policy control.
Details and measurement limits: `ports/orbis/runtime/IDLE_LOOPER.md`.

Memory run-pwn20v0o confirms reuse still costs 80–89 ms packing vs 22–23 ms
transient; raw page-fault counts do not isolate write-watch faults. A separate
stack profile and looper counters instead expose roughly one million empty
polls/s. GPU memory protection/readback and upload-reuse default are unchanged.

87 host tests and native looper run-erbzvoqb pass, including idle threshold,
wake reset, runtime disable and errno preservation. Release and 1,885 Rust
tests pass (38 ignored). Client run-8riw_mkf completes observation/finalizers
and cleanup; its late FPS observer expired and is excluded from timing claims.
Enabled loop intervals were about 3,030–3,050 polls/s. No physical PS4 test.

Run-ftxal961 completed its 600-second observation/finalizers, exit 0 and cleanup.
It completed six input-driven 45-second phases, on/off/on/off/off/on:
4.398/4.647/4.596/4.697/4.716/4.800 presentations/s. CPU cores:
1.377/2.309/1.334/2.280/2.300/1.342. Roughly 40–42% process CPU saved, but no
stable FPS gain. Control marker removed. World/UI render in fresh capture;
local avatar absent (also seen in earlier runs; causality unresolved). Do not
claim full visual correctness or physical performance. Next: profile the
remaining render/packing costs with this idle loop no longer consuming a core;
separately discriminate missing-avatar startup using the old-policy marker.


## 2026-11-02: emulator mapping intersection optimization

The verifier now visits overlapping mapped intervals directly rather than
constructing a copied interval set on every page-protection query. Existing
shared lock, clipping boundaries, permissions and GPU writeback are unchanged.
Patch/test/details: `ports/orbis/emulator/INTERVAL_VISIT.md`.

Candidate: `build/emulator-fd-build/shadps4-interval-visit` (also the current
`shadps4` build), SHA256 37cd3551e5d0b0d4ea44d943d70b0104ac9efd64d35de58b6c1ce11482eb2c6b.
Rollback: `build/emulator-fd-build/shadps4-before-interval-visit`,
SHA256 63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911.
Use explicit executable paths; previous run hashes remain authoritative.

25,604 helper cases match the old algorithm, with no temporary allocations.
Real PageManager nested-watch/readonly-hole test passes. Native run-c4f_8paq
passes full GPU tests and cleanup with no VUID/threading diagnostics found.
Cordial release and 1,885 Rust tests pass (38 ignored).

Candidate client run-rlddhz01: transient/reuse/transient/reuse gives
5.022/4.179/5.138/3.872 presentations/s, pack 24.83/84.80/23.69/86.79 ms/frame.
Earlier reuse was 206–210 ms, but that was a separate live session/workload;
no fixed overall FPS gain is established. Reuse remains slower than transient
within the new run, so `cordial-upload-pages-retain` remains opt-in. Avatar,
world and signs visible in fresh before/after captures. The 540-second run
completed observation/finalizers, exit 0 and cleanup complete.

Same fix published separately in NichlasEk/shadPS4 on branch
`perf/mapped-interval-visit`, commit 3e83fb44. Worktree:
`build/shad-interval-review`. That fork branch's standalone test passes; its
full build is unverified. The running verifier is the legacy e3ce810 checkout
with existing runtime patches plus this isolated change. Do not conflate them.

Next: quantify the remaining CPU write-watch faults/mprotect cost with the
no-copy traversal in place. Preserve GPU-modified readback and live-map bounds.
The intermittent command-pool teardown race remains unresolved. No console test.

## 2026-11-02: upload-page reuse investigated, default unchanged

An experimental pool retains up to 32 MiB of standard 1 MiB upload pages after GPU
completion, within the existing 256 MiB total cap. Unused retained pages yield to
larger allocations; active pages are protected and teardown frees everything.
**Do not enable by default:** two same-process comparisons showed a regression.
The profiling-only `cordial-upload-pages-retain` marker opts in; absence keeps
the previous release-all behavior. Native tests explicitly assert this default.

Run-ijz3o1d_: transient/reuse/transient/reuse gave 4.638/2.569/4.502/2.498
presentations/s. Page retirement fell from 10.87–11.87 ms to 2.19–2.36 ms/frame,
but vertex packing rose from 24–26 ms to 206–210 ms. Similar draw counts.
600-second observation and finalizers completed, exit 0, cleanup complete.
Fresh before/after captures show avatar and world correctly; local files
`build/upload-pages-before.png`, `build/upload-pages-after.png`.

Native run-bu65hfn_ and pressure run-45dyw1ea passed with no VUID/threading
messages found. Pixel tests prove reuse preserves snapshots; pressure test
retains 32 MiB then reclaims it for 256 MiB, rejects another byte, and frees the
large allocation at retirement. Host 87 and Rust 1,885 tests passed (38 ignored),
release build passed. Final-default run-cvyp_z_r also passes, with cleanup complete;
87 host tests pass again after restoring the default.

Next: emulator CPU write tracking, not a larger upload pool. A separate perf
sample (2,379 user-space samples, no lost samples) contains memory invalidation,
page protection and mprotect, but does not prove full causality. Inspect
`build/emulator-fd-source/src/video_core/renderer_vulkan/vk_rasterizer.h`:
ForEachMappedRangeInRange constructs `(mapped_ranges & range)` on each query.
Consider a no-copy intersecting traversal, retaining the lock and exact mapping
bounds; validate CPU-only read-only remapping and GPU writeback before delivery.
Emulator checkout has pre-existing changes; this turn inspected it read-only.
Details: `ports/orbis/graphics/UPLOAD_PERFORMANCE.md` and ignored
`build/upload-pages-*` logs/profiles. No physical PS4 performance claim.

## 2026-11-02: resumed, unused vertex prefix packing

Enabled per-vertex attribute rows below the minimum referenced index no longer
run through conversion/packing. The upload keeps its original size and index
addressing; unused leading bytes are zeroed, and instance/constant attributes
are filled normally. Array draws use their original first vertex. Generic
fallback now iterates attributes before rows to avoid traversing skipped rows.
No index rebasing, cache growth, or smaller upload allocation is claimed.
Profiling control: `cordial-pack-full-prefix` restores full prefix work.

Native run-dwhmpjbv passes all GPU tests, including both policies with indexed
and nonzero-first draws, short conversion, scalar/exact paths, instance rows
and original vertex IDs. 87 host tests, release build and 1,885 Rust tests pass
(38 ignored). No Vulkan VUID/threading messages found in this run or the
unchanged-build control run-lnazlocf. The older teardown race remains unresolved;
clean repeats do not establish a fix. Emulator/donor sources are unchanged.

Same-process run-ldja_x8f (full/skip/full/skip, 600 input events per 60 seconds):
pack 37.87/17.57/38.54/21.63 ms; presentations 4.835/5.147/4.752/4.743 per second.
Skipped-prefix pack time is lower in both comparisons; whole-frame FPS benefit
is not consistently established because the last phase draws more geometry.
The 480-second observation and finalizers completed, exit 0, cleanup complete.
Post-run capture arrived too late and is not after-state proof.
Detailed results: `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`;
local logs `build/vertex-prefix-*`, native run-dwhmpjbv and client run-ldja_x8f.
Remaining larger phases include texture work (~35–37 ms/frame), upload lifetime
and fence waiting (~31–34 ms/frame); timings are nested and cannot be summed.

Default-policy visual check: run-25pcaofo, frame profiling disabled, shows the
avatar, world and readable signs in `build/vertex-prefix-default.png` (leaderboard
still open in that successful capture). The 180-second observation/finalizers
completed; runner cleanup ended the emulator with -15 (SIGTERM), cleanup complete.
Later capture after exit was refused.
All temporary test sessions have ended. No console package/deployment this turn.

## Historical pause 2026-11-01 (resumed 2026-11-02)

At this checkpoint work paused after the exact-format packing commit/push. Resume from this
checkout and the latest commit, not the unrelated enclosing Git repository.
The latest change is a measured packing substep, not a demonstrated FPS fix.

- Latest client: `build/orbis-loader-opt/emulator-runs/run-5yy42me5/`.
  480-second observation and guest finalizers completed, emulator exit 0,
  cleanup complete. Avatar and readable signs were visible before/after.
- Latest native suite: `build/orbis-loader-opt/emulator-runs/run-5atds8gi/`.
  Guest pixel/packing tests passed and cleanup completed, but validation is
  **not clean**: emulator.log around line 56286 reports simultaneous command
  pool/buffer access by shadPS4:GpuComm and shadPS4:Present, followed by
  `VUID-vkCmdCopyBuffer-commandBuffer-recording`, during resource teardown.
  Cause remains unresolved. Do not report this as a clean Vulkan validation
  pass or assume it was caused/fixed by the packing change.
- Local measurements: `build/vertex-{scalar1,exact1,scalar2,exact2}.json`;
  aggregate log `build/vertex-policy-measurement.log`. Captures:
  `build/vertex-exact-before.png`, `build/vertex-exact-after.png`.
  These generated/proprietary artifacts stay ignored and local.
- 87 host tests and 1,885 Rust tests pass; 38 Rust tests ignored. Linux release
  build passes. Build/test logs use the `build/vertex-exact-` prefix.
- No new interactive launch is needed during this pause. Saved session remains
  private in `/home/nichlas/.local/state/robdux-ps4/session`; never print tokens.
- Resume by inspecting the emulator teardown validation messages. Then measure
  the remaining generic vertex conversions/dense-prefix packing before another
  optimization. Preserve vertex IDs, instancing and immutable GPU snapshots.
  Repeat same-scene controls and distinguish lower pack cost from total FPS.
- No SDK/donor/compiler/emulator source change, console package or physical
  PS4 validation in this step. Input/control testing remains deferred.

## 2026-11-01: exact-format vertex packing

Enabled attributes already matching the packed representation now use fixed-width
copies without per-component dispatch. Unaligned input is supported; conversion,
normalization, padding and instanced data retain the generic path. Validation
still precedes all writes. No additional cache or memory budget.

Native run-5atds8gi passed the complete GPU suite with Vulkan validation and
cleanup, including a byte-exact comparison across mixed layouts. All 87 host
tests and 1,885 Rust tests pass (38 ignored); release build passes.

Real-client run-5yy42me5 compared scalar/exact/scalar/exact in the same horse
scene: pack time 83.55/73.42/79.83/81.81 ms per frame. Workload grew in the last
phase; normalized pack cost was 1.843/1.616/1.880/1.620 ms per uploaded MB.
This supports a narrower packing improvement, NOT a proven total FPS gain:
presentation rates were 3.419/3.443/3.416/3.332 per second. Avatar and signs
were visible before/after. Profiling control is `cordial-pack-scalar`.
See `ports/orbis/graphics/UPLOAD_PERFORMANCE.md` for exact workload limits.
Next: generic attribute conversion and dense-prefix work, preserving vertex IDs.
Donor SDK/compiler/emulator unchanged; no physical-console test or deployment.

## 2026-11-01: replace unused texture cache owners

The 128-slot / 32 MiB texture cache now replaces least recently used owners
that were not used by the completed submission. Preflight prevents partial
eviction when the incoming image cannot fit; all destruction remains after GPU
completion. GL sources remain valid. No larger memory budget or emulator change.

Real-client run-s4af3ek8 measured the old policy then replacement twice in the
same Steal a Wild Horse scene, at 600 pointer events per 60 seconds. Clean timing
windows: 3.085 presentations/s baseline, 3.377 and 3.350 with replacement.
Texture phase 58.38 ms/frame fell to 35.93/35.88 ms. Avatar and readable scene signs
were visible before/after. This remains far from playable; vertex packing is
now the larger measured phase at about 88 ms/frame. Rebuilding is reduced, not
eliminated, and intermittent avatar visibility is not established fixed.

Native run-ilzbhhf4 passed the entire GPU probe with Vulkan validation,
including exact pixels under cache pressure and reloading an evicted source.
87 host tests, release build and 1,885 Rust tests pass (38 ignored).
The 420-second client run completed observation/finalizers, exited 0 and
cleaned up successfully. No temporary session remains from these tests.
Details and control marker: `ports/orbis/graphics/UPLOAD_PERFORMANCE.md`.
Donor SDK/compiler/emulator unchanged; no physical-console test or deployment.

## 2026-10-31: bounded descriptor capacity performance change

Default retired-descriptor capacity is now512 instead of128. The same-scene
A/B/A/B experiment run-m_kreljy reduces descriptor allocation+retirement from
38.9–40.9ms/frame to0.087–0.099ms/frame in both512 phases, retaining306–335
entries. All shader-visible bindings still rewrite per draw; recycling and
capacity shrink happen after GPU completion. Resource-table ceiling is32MiB
plus metadata (previous8MiB). Profiling-only compact marker restores128.

Active input was10Hz throughout. Phase rates2.677/3.265/3.106/3.156 are from
complete capture-free windows with Vulkan validation enabled. Specific native
work is reduced, but no fixed total-FPS gain or smooth playability is claimed.
See graphics/UPLOAD_PERFORMANCE.md for counters, test evidence and next costs:
texture snapshots, vertex packing and submission waits. Donors/emulator are
unchanged. Original horse-scene text fix and first-spawn input are verified
below; physical PS4 remains untested. A final validation-disabled run
(run-_qxb0f6l) still measures 2.581 active presentations/s with frame profiling,
424.6 draws/frame and an absent avatar in this startup. It completes its
240-second observation and cleanup. Do not call the intermittent input issue
fixed or compare its different scene directly with the A/B/A/B FPS.

Final native graphics suite run-2zidcsek passes with production capacity
restored after controls, cleanup complete and no validation/crash markers.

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

## 2026-10-31: strict WQM coordinate component fix

The defect is in the PSBC dependency's NIR texture-coordinate hoisting, before
ACO instruction selection or shadPS4. `build_coordinate()` returned the entire
input vector; its caller extracted component zero for every axis. The owned
`prepare-volume-compiler.py` overlay now returns `nir_mov_scalar(b, scalar)`
to retain the resolved component. Donor source/archive remain unchanged and
the additional source is SHA256-pinned in volume-compiler-origin.json.

Standalone shader_pair_probe now optionally exports bridge SPIR-V and PSBC
with run-emulator.py `--shader-pair-capture`. It is compile-only, not a draw
claim. Four bounded private files are required, chmod0600 on host finalization,
and reported by size/hash. No-capture control run-i6mnrcka passes
with no exports; invalid probe/flag combination is rejected. This probe and
control-client are used because the
native Orbis client has no Linux Cordial MCP endpoint. No engine hooks or raw
client shaders/assets are committed.

Evidence: run-1u2in632 captured correct bridge UV but duplicated X in PSBC GCN.
An isolated Linux build of the adapted compiler reproduced byte-identical
machine code. NIR/ACO stage dumps localized it to coordinate hoisting. A local
host compiler with the scalar fix matches native run-tl9s4u95 byte-for-byte
(fragment PSBC2864bytes). Capture outputs have mode0600, complete cleanup.

The independent asymmetric nearest-texture regression uses divergent flow and
normal/swapped axes. Unfixed run-ajl_kfji fails at pixel(9,1): green144 instead
of16, exactly the X component. Fixed run-h460p0y7 passes all320 pixel checks and
the entire integer_vertex_probe, including18816 derivative/coverage checks.
Both terminate cleanly via runner cleanup; no validation/crash markers.
`cargo build --release` and `cargo test --workspace` pass (1885 tests).

Real client run-8qosilj_ uses the unchanged default shadPS4 binary and the fixed
Orbis compiler. Private session resumes and +1 Speed Dragon Escape reaches a
rendered world with readable labels and textured surfaces. Local screenshots:
build/compiler-stages/world-play.png and world-play-clear.png. This is a new
scene smoke test, not a matched before/after of the original horse-game signs,
a performance measurement, or physical PS4 verification. The360s run completes
exit 0, guest PASS, observation/finalizers/cleanup complete, no validation/crash
markers. Revisit that exact
scene before declaring every world-text/material issue resolved.

## 2026-10-31: duplicated texture coordinate identified; offline causal control

New native analytic fixture in integer_vertex_probe covers dFdx/dFdy/fwidth
and smoothstep alpha with horizontal/vertical/mixed signed slopes, varying and
FragCoord sources,18816 interior pixels across all quad parities. Full suite
passes baseline run-zpuncfjq and native-interpolation candidate run-e088lifb,
cleanup complete. Initial coverage reference was wrong: this SDK resolved
std::abs(float) to integer abs even with cmath; the CPU reference now uses an
explicit float sign selection. Failed development runs remain under build/.

An opt-in native interpolation diagnostic bypasses the RenderDoc barycentric
debugger limitation. Patch: ports/orbis/emulator/native-interpolation-diagnostic.patch.
Candidate: build/emulator-fd-build/shadps4-interpolation-diagnostic, env
ROBDUX_NATIVE_INTERPOLATION=1, always a fresh profile/cache. Baseline binary and
original source checkout were not overwritten; hashes in emulator/README.md.
This flag is NOT a graphics fix. run-tvlosn4z still shows stripes, but completes
300s, exit 0, guest PASS, observation/finalizers/cleanup complete. Private capture
_frame577.rdc is400628665bytes. The original fragment shader is now debuggable.

Private build/rd-native-debug/status.txt records pixel history at raw(220,500):
selected event1413 primitive0, full755-step trace completed. Fragment UV input
is (0.0456792675,0.711547196), but the first diffuse sample uses
(0.0456792675,0.0456792675). Both input components are available and distinct;
the translated sampling coordinate duplicates X. The locally captured API
shader requests the original vec2 varying for that diffuse sample.

The generated SPIR-V contains five vec2 constructions using the X value twice.
A private offline control replaces only their second component with the already
loaded Y value. At event2482, correcting the first construction restores poster
images; correcting all five restores readable world text and sign contents,
retaining the rest of the original fragment shader. Restore is byte-identical.
Images: build/rd-native-debug/coordinate-corrected.png and
coordinate-corrected-five.png. These are world intermediates before final
composition, not a fixed live client. Do not commit captured shaders/assets or
promote capture-specific numeric IDs/patches into production code.

NEXT: identify which translation stage first duplicates Y: bridge-generated
SPIR-V -> PSBC/Mesa/ACO GCN -> shad recompiler. Inspect the owned compilation
outputs, then create a small independent regression case and fix that stage.
Current proof localizes the semantic defect but does not yet distinguish PSBC
from emulator translation. Native interpolation alone does not fix it.
Private trace steps/inputs/generated SPIR-V/control scripts are under
build/rd-native-debug and build/rd-native-*.py. No temporary processes should
remain. No physical PS4 or performance claim.

## 2026-10-31: offline fragment path narrowed with pixel history

No new client launch or emulator rebuild in this increment. Reused the private
run-1xobzt7_ frame499 capture. Its world target10410 is R10G10B10A2_UNORM and
vertically flipped relative to the final displayed frame. Pixel history at
raw(950,600) identifies draws2102/2109; raw(220,500) includes1709/1723/1755.
Do not use final-screen coordinates directly on this intermediate target.

At event2109, offline replacement of FS11145 with two original diagnostic
shaders compares hardware UV interpolation with explicit per-vertex barycentric
FMA. Across1280x720 only28 pixels differ, at most1 RGB step out of1023; no
larger differences. Both use captured vertex outputs and captured draw state.
This does NOT prove the original translated shader computes the same UVs.

A third diagnostic samples the existing image0 (set0/binding4) through sampler0
(set0/binding9), displaying red intensity without ordinary lighting/alpha math.
It restores recognizable world text and sign contents, while changing intended
colours/opacity and many other draws that share FS11145. This is diagnostic
replay only, not a production fix or replacement for Roblox's fragment shader.
Next narrow the original translated fragment path: its interpolant calculations,
texture coordinates/derivatives and red-channel/SDF/alpha processing. Do not
claim a specific arithmetic instruction is faulty yet.

Reusable owned harness: ports/orbis/graphics/replay-text-diagnostic.py, launched
by qrenderdoc --python from repo root (embedded Python does not define __file__).
Verified output build/rd-text-verified/report.json: completed=true,
restored_byte_equal=true; atlas output byte-identical to the earlier experiment.
All capture resources, images and binaries remain ignored/private in build/.
No engine hooks, live client mutation, public assets, or physical PS4 test.

## 2026-10-31: isolated RenderDoc capture enabled

Optional runner flag --renderdoc-library accepts a local librenderdoc.so,
creates a per-run Vulkan layer manifest, enables shad's existing integration,
and records the library SHA256. No system installation/layer registration.
Local signed Arch RenderDoc1.46 package extracted under build/renderdoc-local.

Native control run-1n0yaqhg and capture run-lpherlux both pass the complete
integer_vertex_probe, cleanup complete, exit-15 after PASS. Capture run produced
_frame100.rdc (16600801bytes), and embedded RenderDoc Python replay succeeded:
1682 actions,6 textures. Temporary controller must pump ReceiveMessage until
target exit. The initial immediate-disconnect attempt run-3u3jwrd5 exited141
without PASS/capture; this is retained as a diagnostic failure, not hidden.
This establishes host capture/replay, not a world-stripe fix or PS4 validation.
See ports/orbis/graphics/DRAW_ISOLATION.md for scope/privacy.

Real client run-1xobzt7_ completed360s with exit 0, guest PASS, cleanup,
observation and finalizers complete; no VUID/Validation Error/RBXCRASH markers.
Private world capture _frame499.rdc is350208900bytes and replays successfully:
569 actions,300 draws,60 textures,26 vertex/fragment pipeline pairs.
build/rd-world.png confirms the avatar and striped world signs in this run.
Analysis stays under ignored build/rd-world-analysis; never publish captures.

At event900, the world-text pipeline (VS11146/FS11145) samples intact2048x2048
red-channel glyph atlas ResourceId21922. Its post-VS UVs vary in both axes:
first quad u0.09130859375..0.1103515625,v0.05615234375..0.07421875.
Thus CPU-upload corruption and collapsed vertex-shader UVs are not supported
for this sampled draw. Do not generalize this to all textures/draws.
The shader has five sampled resources; RenderDoc access index0 is this atlas,
NOT the bridge's original sampler slot0. Index4 is a different packed texture.
The atlas readback is zero at event813 and populated at event900. That earlier
readback alone is not evidence of corruption; read at the actual consuming draw.

Next: distinguish fragment interpolation from fragment calculations on the
world-text path. RenderDoc1.46 reports fragment debugging unavailable because
SPV_KHR_fragment_shader_barycentric / FragmentBarycentricKHR are unsupported.
Capture/replay and post-VS readback work; CPU fragment stepping does not.
No stripe fix, performance improvement or physical PS4 result claimed.

## 2026-10-31: selected program5 UV and texture data captured

run-ri33b1bj completed600s, exit 0, cleanup/observation/finalizers complete.
Six explicit one-presentation diagnostic leases sampled program5 ordinals
0/10/30/80/160/220. Packed float UVs at attribute4 vary in both coordinates.
The CPU diffuse inputs include an intact2048x2048 R8 glyph atlas and two
intact150x150 RGBA avatar images. No stripe corruption was seen in these
CPU images. Private captures: build/draw-samples-ri33b1bj/.

The optional third field in cordial-draw-omit selects an ordinal (0..4095).
Capture is profiling-only, bounded to16 UV pairs and32MiB of defined CPU2D
texture shadows, fixed0600 files. GPU-only/3D/cube inputs remain unavailable.
No engine hooks or account/session contents are captured. See DRAW_ISOLATION.md.

Independent-uniform varying fixture added: native run-zi6sm63u passes256
spatial pixels and the complete prior suite, guest_pass/cleanup true
(runner-15 after PASS).86/86 host tests pass. All temporary runs have ended.

The striped world signs remain unresolved. Valid-looking CPU data does not
prove correct GPU texture/cache, interpolation or fragment sampling. Next
inspect an actual affected GPU draw. RenderDoc is not installed on this host;
shad's source has optional integration, but no GPU capture was made in this
increment. Do not claim the independent-uniform fixture proves the exact
post-optimization varying/register count. No physical-PS4/FPS claim.

## 2026-10-31: striped world signs isolated to program5

Native client run-5kc0_omy completed600s, exit 0, cleanup/observation/finalizers
complete; no RBXCRASH/VUID/Validation Error markers. Baseline/omitted/restored
captures identify program5 as the source of striped sign contents and world
text: omitting only that program removes the contents while keeping sign
frames and screen UI; restoring it restores the stripes. This is NOT a fix.
Avatar was absent already in the baseline; do not attribute that to omission.

New profiling-only diagnostic consumes data/cordial-draw-omit (`PROGRAM FRAMES`,
1..120 frames; `0 0` restores), expires automatically within60s and records
omitted draw counts. Both120/12-presentation leases auto-restored; an invalid
121-frame request was rejected. Bounded0600 shader API captures remain ignored.
See graphics/DRAW_ISOLATION.md. The standalone client has no MCP endpoint.

The actual API interface has sparse inputs0/2/4 with24-byte interleaving and
seven mixed-width varyings, plus2D/3D/cube samplers. An independently authored
fixture now tests that input/varying structure. Final native run-hvdd2j36
passes all192 spatial pixel checks, explicit omission/disabled-profiling
controls and the complete prior suite (guest_pass/cleanup true, runner-15
after PASS).86/86 host tests pass.

Next: inspect the diffuse texture and packed UVs at a selected program5 draw,
then its actual fragment/sampler path. Generic RT pitch, projective interpolation
and sparse input/seven-varying tests do not reproduce the stripes; do not
repeat those as if the client bug were fixed. No performance or physical-PS4
claim. Temporary client/emulator sessions ended.

## 2026-10-31: combined upload, texture and control investigation

run-29ls1ysx:600s native client, exit 0, cleanup/observation/finalizers complete.
First-spawn W/S/D/A visibly move the avatar in Steal a Wild Horse without
respawning; Escape opens the menu. Space delivered but jump not established.
This does not prove the earlier intermittent first-spawn problem fixed.
See runtime/GAMEPLAY_KEYS.md for exact captures and modal handling.

Bounded profiling now measures exact immutable vertex/index duplicates,
retaining at most64 references and hashing16MiB per submission. Six capture-free
world windows cover34.33% of uploaded bytes; exact matches account for1.31% of
checked bytes. This biased sample does not justify a new cache or exclude
missed duplicates. No FPS or further performance improvement is claimed.

Striped world signs remain. An owned spatial RT fixture passes130x66/256x128
textures and ordinary/projective sampling in run-oyf0jh_5; the simple tested
pitch/perspective cases do not reproduce the client symptom. Next: isolate
the affected draw/program and actual attribute/texture layout. Do not patch
texture pitches or disable mipmapping without a failing case.
Final native run-gnc97odq also passes128 spatial samples including packed
`.yw` UV and independent varying guards, duplicate-counter/reset checks and
the complete existing pixel suite.86/86 host tests pass.
Full numeric evidence: graphics/UPLOAD_PERFORMANCE.md. Private inputs/session
remain local; no physical PS4 or installable/playable package claim.

## 2026-10-31: descriptor cache A/B/A measured

Unchanged production a86e305, run-h5z7twc4, same live horse-game session.
Ignored local observer toggles existing profiling marker automatically after
four capture-free windows per phase, discarding one warm-up window per switch.
All12 windows have zero readbacks. Descriptor allocation+retirement per draw:
on194.72us, off260.43us, on177.25us. Individual window ranges do not overlap;
this establishes25.2-31.9% lower descriptor cost, not equivalent gameplay FPS.
Mean30-frame windows10.957/11.843/11.824s do not show matching total recovery.
Full evidence and limitations: graphics/UPLOAD_PERFORMANCE.md. Raw safe numeric
results: ignored build/descriptor-aba-results.json. No production code changed.
Full600-second observation completed: exit 0, cleanup/finalizers complete, no
crash/validation markers. Temporary emulator ended. Observer completed all
phases and restored cache on. Final capture still shows
world/avatar with existing striped signs. Next work should address remaining
measured costs, not enlarge cache budgets based only on this improvement.

## 2026-10-31: bounded descriptor retirement cache

Optional profiling now separates descriptor/texture/page/record/cache/target
retirement costs. Baseline run-hf9k7w4f completed240s normally. Post-join
window180:1.345s retirement,0.905s descriptor release,0.296s textures,0.129s pages.
A bounded cache retains128 completed pool/set/layout triples; only exact layouts
match and all bindings are rewritten. Entries are removed before reuse, so
in-flight draws cannot alias. Overflow/failure/full teardown destroy pools.
Donor driver and existing texture/upload budgets are unchanged.

Profiling-only marker `cordial-descriptor-cache-disabled` disables reuse and
drains retained pools at retirement. Defaults to enabled. Host86/86 passes.
Final native run-nbf2i1hx passes complete pixels and strengthened on/off/on
512-draw tests: changing uniforms retain correct RGBA and snapshot isolation,
capacity128, no retained entries/reuse when disabled, reuse after reenable.
Two earlier fixture errors (no uniform, then wrong scaled-alpha expectation)
are documented in graphics/UPLOAD_PERFORMANCE.md; no false PASS claims.

Real candidate run-v3n2drnx completed300s with exit 0, cleanup and guest finalizers
complete, no crash/validation markers. Fresh capture shows avatar/world;
striped signs persist. The attempted live disable marker arrived at observation
end, so same-session client A/B is still missing. Do not claim FPS improvement.
Current tests verify behavior and bounded ownership, not end-to-end playability.
No temporary emulator remains. Next: get timely same-session cache on/off/on
windows (mode markers reset partial windows), then inspect remaining retirement
costs; do not enlarge resource budgets on speculation.

## 2026-10-31: same-session texture control and vertex layout decoding

Native standalone uses the existing runner/control client (no MCP endpoint).
Profiling-only data marker `cordial-texture-upload-transient` switches back to
per-upload allocation; remove it to restore reuse. Changes reset partial timing
windows. Default/off-profile behavior remains reuse. Native pixel tests now run
the complete texture-storage suite with both lifetimes; run-adkx2zj0 passes.

run-biwnfgo6 completed 420 seconds, exit 0/cleanup true, no crash/validation
markers. Same-server reuse/transient/reuse captures all show the local avatar.
The earlier missing-avatar observation is not a deterministic reuse regression;
its cause is still unknown. Existing striped signs remain in both modes.
Capture-free texture timing windows: reuse 1.293/1.291s, transient 7.052/6.165s,
restored reuse 1.136s. Upload counts and limits are in UPLOAD_PERFORMANCE.md.
This supports the localized optimization, not a gameplay FPS/playability claim.
Later CPU build activity is excluded from the cited timing windows.

Vertex packing now decodes active attribute layouts once per draw, preserving
validation, arithmetic and output order. Final host86/86 and native full pixel
suite run-tigv2ab1 pass (including both upload lifetimes), cleanup true and no
validation-error matches. The texture A/B/A run predates this vertex change;
do not claim it measures the vertex improvement. Frame retirement is not yet
optimized; separate its texture/descriptor/page-release costs before changing
resource retention budgets. Final candidate run-3hxi_cnh shows world and avatar;
240-second observation, Activity teardown and guest finalizers completed. Runner
cleanup exit-15, not exit 0; cleanup complete/non-forced, no crash/validation
markers. Existing striped textures remain. No temporary emulator remains.

## 2026-10-31: reuse completed texture transition commands

Performance work, no movement tests. Split optional graphics timing into texture
lookup/snapshot/fence wait, descriptor allocation and uniform copying. Baseline
run-baddkq10 reached the horse game's3D scene and completed240s normally.
Texture creation dominated (13.60/13.83s in windows60/90); actual texture fence
wait was only0.146/0.151s. Native command allocation reserves16MiB per buffer.

Linear and tiled texture uploads now share context-owned recording storage.
Every upload still waits for completion before reset/reuse. Full native device
teardown releases it; failures retain existing safe retirement behavior. This
retains one16MiB recording buffer plus metadata, not extra cached texture data.
Host86/86 and complete native pixel suite run-ql88e65n pass, cleanup true,
validation enabled; texture-storage checks cover retained upload handles and
existing mutation/mip/deletion/snapshot pixels. Native standalone still has no
MCP; the existing runner and control-client are used. Donor driver unchanged.

Candidate run-0p0qaeq9 reaches3D. Window60 has13261 draws,1271 texture waits,
texture work2.124s vs baseline13302 draws/1320 waits/13.603s. See
ports/orbis/graphics/UPLOAD_PERFORMANCE.md. This is promising phase localization,
not a matched FPS benchmark. Candidate completed 240 seconds: exit 0/cleanup
true, no crash/validation markers. Texture cost stays low in windows150/180
(2.009/1.878s); packing and frame retirement remain expensive. Late capture has
no visible local avatar (cause unresolved); existing striped signs remain.
Do not claim full visual correctness. No emulator from these runs remains.

## 2026-10-31: graphics phase localization and uniform clear size

Performance remains the priority; no movement/control testing. Added opt-in
`--client-frame-profile` to the existing native runner (standalone has no MCP).
Inclusive GL/draw/uniform/pack/present/wait/retirement wall-time windows are
bounded and contain no auth values. Do not sum nested phases or claim FPS.
See graphics/UPLOAD_PERFORMANCE.md for interpretation and exact evidence.

Baseline run-ppqkg0lf completed its 600-second observation, exit 0 and cleanup
true; authenticated home, horse details and the 3D scene were captured. Uniform
processing dominates draw recording. Changed its unconditional 256 KiB scratch
clear into a checked clear of just the uploaded prefix. Padding/short UBO tails
remain zero. Existing native pixels cover the short binding plus adjacent
canary, 14 UBOs, large arrays and snapshot isolation. Sequential native
run-4jhhexu8 passes all pixels and timing assertions, cleanup true; no validation
error matches. Timing assertions check exact phase counts and disabled behavior.
Host86/86 passes. Candidate run-lhoqc9up reached the 3D world and completed
240 seconds: exit 0, cleanup true, no crash/validation markers. Existing striped
textures remain. Its scene has more submits than baseline and worse aggregate
timings; this is not a matched benchmark or proof of a speedup.

Before-change ELF is ignored build/client-before-uniform-zero.elf. One early
native test briefly overlapped the baseline and was stopped; do not use it for
performance evidence. No user-visible FPS improvement is established. Next:
compare the same active game scene, then split uniform descriptor allocation,
texture snapshot lookup/upload and internal texture fence time if still costly.
Cache capacity changes or GPU lifetime shortcuts are not justified by this data.

## 2026-10-31: actual hot allocation path is ALooper polling

User still prioritizes performance; no gameplay control tests performed.
An ownership-node cache candidate passed its tests but real-client counters
reported ZERO requests. Candidate/cache test removed; ignored build/ retains
experiment evidence. Do not resurrect it as a Roblox performance fix.

Opt-in --client-native-allocation-profile samples native malloc/new callsites
(no payload/allocation pointers/engine hooks). The exact owned ELF must be
preserved and symbolized with llvm-addr2line -i, including outer inline frames.
run-pmpbq39o, 240s: malloc399310066, new397162315 (overlapping counts).
About98% of new samples originate at looper.cpp's per-poll Registration copy
and pollfd reserve, rather than the guest heap. See runtime/HEAP.md and LOOPER.md.

The fix uses per-call stack snapshots for up to16 registrations plus wake fd;
larger sets keep vectors. No timeout/readiness changes or artificial sleeps.
Native NDK looper fixture now covers20 registrations and recursive polling from
a callback. Host86/86 and native run-k7ij69np pass. The initial fixture failed
its stale expected callback count1; the new recursive case correctly makes2.

Standalone looper counters now print every10s without requiring the web bridge.
One actual client worker polls timeout0 about a million times/sec, mostly
TIMEOUT, zero errors. Removing allocation churn does not remove that busy loop.

Post-change real-client run-cob2c8qi reaches horse-game3D. Its matched ELF is
build/looper-stack-profile.elf. A10s99Hz cycle sample has2271samples,680native:
memset176, Guard92, vertexpack80, memcpy76. malloc/bin bookkeeping no longer
appears among the leading sampled functions. Still no matched FPS benchmark,
physical console proof, or claim of acceptable game speed. Final observation
and allocation totals are recorded in LOOPER.md:300s exit 0/cleanup true,
669presentations; malloc9.96M/new7.16M versus old399M/397M over240s.
No RBXCRASH/VUID. All temporary emulator sessions ended. Next isolate zeroing/packing
and remaining poll costs; do not mask legitimate timeout0 with fabricated waits.

## 2026-10-31: reduce draw upload and exhausted-trace overhead

User explicitly prioritizes performance; control tests are deferred.
See ports/orbis/graphics/UPLOAD_PERFORMANCE.md for evidence and limits.

Vulkan draws now pack directly into immutable mapped upload storage, avoiding
one scratch allocation/free and one full payload copy per draw. Source
validation runs before reserving that storage. Copying fallback remains for
host callbacks and probe A/B control; uniforms retain their copying path.
The capped GL logger now skips formatting/locking after saturation and can
still be explicitly rearmed. No donor/emulator changes in this increment.

86/86 host tests pass. Native full integer/instancing/upload/pixel probe passes
in run-urhkohhy and final run-4_a4iucx with Vulkan validation and cleanup.
Six alternating copy/direct rounds check independent red/green snapshot pixels.
Recording timings are noisy: no speedup claimed from these tiny benchmarks.

Real direct-upload client run-egvp3nfd completed 420 seconds normally, 736
presentations, no RBXCRASH; rendered horse-game scene with visible avatar.
Final client run-5f0d7iml rendered horse-game 3D scene and completed 300 seconds
(exit 0, cleanup true, 482 presentations, no RBXCRASH/VUID). Both sessions ended. Existing striped world signs remain.
No movement/control test in either run.

Final private matched-ELF 10-second profile: 2211 samples, 1009 in native ELF.
memset 9.59%, malloc 7.37%, __bin_chunk 7.24%, vertex packing 4.75%, memcpy 2.99%,
registry Guard 2.71%. Allocation owners are not established by leaf samples.
The earlier run's profile has no preserved matching debug ELF; do not symbolize
it against the later relink. All raw files remain ignored under build/.

Low presentation progress persists. This is verified removal of redundant work,
not proof of an acceptable frame rate or physical PS4 playability. Next isolate
allocation ownership and CPU/GPU frame phases; guest ownership-set node traffic
is a concrete source-code lead but not yet attributed by profiling. Do not
revisit control tests before the requested performance work.

## 2026-10-31: Linux/Orbis comparison and performance priority

See ports/orbis/runtime/INPUT_COMPARISON.md. Same APK/library hashes verified.
Linux control uses --host-libc diagnostic, separate existing authenticated profile,
headless sway Xwayland, MCP input/capture. Xvfb stalls at2frames; ptrace denied,
no system permission changes. Working virtual Linux displays/clients cleaned up.

Linux Zoo Tycoon with startup seed OFF: W2s no first-spawn motion, then UI Respawn
and W2s visibly walks through entrance. This reproduces Orbis's symptom in Linux;
do not claim it is uniquely an Orbis lifecycle defect. Linux default seed ON was
not tested. Fresh Linux horse game with seed OFF: first-spawn W2s DOES move to
fence after welcome panel/leaderboard dismissal. Game/dialog differences remain.
Linux world signs/text are legible versus native striped/missing world text.

Orbis horse run-1vhr4l5j joins/rendered the3Dscene, but user requested visible
handover before W testing. Deliberately stopped, not a crash or movement failure.
Visible run-cfe6sck_ uses --client-pad (pointer controls, not direct keyboard test),
600s observation. It has now ended normally; no emulator is left running.

User prioritizes clear performance problems as well as controls.10s99Hz sample
from visible run:1653 samples; malloc10.83%, __bin_chunk10.83%, memset5.81%,
Guard2.84%, thin texture packing2.78%. Allocator lock/bin handling is a measured
CPU hotspot, not yet a proven causal frame-time bottleneck or graphics-only
allocation source.Callchain unwinding is incomplete for more than half the samples. Linux reported roughly
38-44FPS during inspected scenes; not a controlled FPS comparison. Next measure
allocation rate/ownership and CPU/GPU frame phases; no performance fix claimed.

## 2026-10-31: correct diagnostic mouse deltas; first-spawn still blocked

Private pointer commands now pass actual x/y changes rather than unconditional
zero deltas; first unknown position and stationary buttons remain zero. This
matches Linux Cordial input.rs::mouse_delta. Native optimized client builds;
activity_boundary and android_scanned_input host checks pass. See the appended
2026-10-31 section in ports/orbis/runtime/GAMEPLAY_KEYS.md for exact evidence.

run-1mtr5r6l:400 actual alternating8px moves over120s from Play, with logged
nonzero deltas through start/load. No visible W motion afterwards; local avatar
absent, world/UI still animate. Leave returned to Home. A second join was cut
off by the600s deadline, NOT a crash. Exit0/cleanup,1330presentations.
run-mz_wa6xq:105 early W500ms press/release pairs over110s, spanning start/load.
Visible avatar, but later W2000ms still no displacement. Escape works. Proposed
respawn control hit360s deadline before completion, NOT a positive result.
Exit0/cleanup,869presentations. Neither run reported RBXCRASH/allocation rejection.

No new playable-first-spawn claim, no automatic input streams. Prior successful
respawn movement remains run-76xase85. Next compare another experience and a
normal Linux Cordial run with the same APK to separate game-specific spawn from
Orbis lifecycle behavior. Keep session material private. No emulator left running.

## 2026-10-30: partition TLS registry; respawn-only movement observed

See `ports/orbis/runtime/TLS_REGISTRY.md`. TLS operations now have their own
registry lock and 256 collision-chain buckets; native key lifetime stays
locked. Mutex/condition semantics and storage unchanged. New NDK guest checks
128 keys, colliding chains, four-thread isolation, deletion and mixed locks.
Old implementation + fixture run-x63bj7t5 PASS; changed run-jlqiuv_9 PASS;
native TLS run-igyjxpiy PASS; host86/86 PASS. Single fixture timings are not
a speed claim. Optimized native build remains build/orbis-loader-opt.

Real run-76xase85 completed600s, exit 0, cleanup complete,1179presentations.
No VUID/RBXCRASH/allocation rejection; zero upload continuations (budget rollover
not exercised). Existing flags callback loaded=0/failed=1 despite entering world.
Real run-76xase85 loaded Zoo Tycoon and a visible avatar. Initial W gave no
visible movement. UI Respawn (startup hover seeding OFF throughout) returned
to the world; W/S then moved forward/back, D/A right/left, with fresh captures.
This establishes respawn-only movement in this run; first-spawn input is still
broken and repeat-launch stability unproved. World text/rendering defects remain.
Two loading/respawn CPU samples show Guard 3.21%/3.72%, with allocation/clearing
now prominent; these phases differ from the prior stalled sample, so do not
call this a controlled speedup. Raw perf files stay ignored/local. Next: isolate
first-spawn versus respawn platform lifecycle, and profile allocation/upload
churn in a matched scene. Do not force a respawn or add blind input events as a fix.

## 2026-10-30: preflight and continue frame upload payload

See graphics/UPLOAD_CONTINUATION.md under ports/orbis. Draws preflight combined
vertex/index/texture/uniform payload before uploading their inputs. If older
work fills256MiB, submit/wait/resume via the existing frame owner and rebind the
complete draw. Budgets unchanged; active queries and a single oversized draw
still reject safely. Old path run-sni7ju99 fails real288MiB synthetic workload;
fixed run-i4nf_z0e passes full native graphics with colour/depth/stencil retained,
no implicit presentation and Vulkan validation. Host86/86 pass.

Real run-fdotllk9 completes600s, exit 0/cleanup, no VUID/crash/allocation rejection,
but stalls at646 presentations after UI Respawn while polling continues.
No upload continuation occurred in this replay, so use deterministic regression
for memory-fix evidence. Capture timed out; respawn-alone motion remains unproved.
10s CPU sample3256:20.36% registry Guard in mutex.cpp,4.48% TLS find_key.
Next investigate contention/linear lookup separately; sample shares are not FPS
or proof of the stall cause. Raw samples private in ignored build/. No emulator
left running. Optimized build-dir remains build/orbis-loader-opt.

## 2026-10-30: input startup controls and first observed W/S movement

See ports/orbis/runtime/GAMEPLAY_KEYS.md. Linux Cordial already has NewGameSeed
for the dead-WASD/live-Escape symptom. Ported a bounded250ms schedule behind
control-client.py --game-seed on/off, OFF BY DEFAULT: neither8s nor120s fixed
initial movement in Zoo Tycoon. --move now exposes pure pointer hovers.
Native activity run-8yqv7sha and86 host tests pass; optimized final client builds.

run-o_q8d6l0: first spawn stays still; after UI Respawn plus a90s hover stream,
W moves towards the entrance and S moves back/turns. Fresh screenshot evidence
is in ignored build/seed-respawn-*.png. Respawn and hover stream are confounded.
run-8viw4wei:120s hovers still fail first spawn. Both runs complete600s, exit 0,
cleanup, no VUID/crash/storage rejection. Control respawn test timed out before
its subsequent key request; do not count that as movement evidence.

Final default-off run-tz3994qk reproduces stationary first-spawn W, then crashes
AFTER UI Respawn and BEFORE post-respawn key test: exit133, cleanup complete,
no VUID. Exact adapter error: texture/uniform FRAME upload budget,
snapshots1483 payload259083632 reserved171180032 pages148,
CPU textures262699664 targets44564800. This is PS4GL_UPLOAD_BUDGET256MiB,
not the CPU texture-storage budget512MiB. No storage rejection.

Next: safely submit/continue before a draw exceeds upload budget, preserving
render targets/depth/stencil/query state; never flush midway through current
vertex/uniform bindings. Then repeat respawn-alone control. Movement after
first join remains unresolved; no proven general workaround or playable claim.
All temporary runs ended; no active emulator left. Donor/client code unchanged.

## 2026-10-30: thin tiled upload acceleration

See ports/orbis/graphics/THIN_UPLOAD.md. The native uploader now reuses64
oracle-derived local offsets per level and one origin per8x8 tile, only for
32-bit DISPLAY_1D_THIN single-sample surfaces. Other layouts fall back. Donor
code and archives are unchanged; no extra heap/cache. Exact byte comparisons
cover odd dimensions, independent volume slices, padding, guards and six
fallback variants. Native GPU run-3_oqdqk3 passes with Vulkan validation;
86 host tests pass. Single1024x1024 packing sample53.680ms ->1.645ms is a
microbenchmark, NOT gameplay FPS or physical-device evidence.

Real run-qje9170r reaches textured Zoo Tycoon world and working Escape menu.
Completes360s, exit 0, cleanup complete,736 presentations/13 inputs, no VUID,
RBXCRASH, storage rejection or mip-upload failure. Counts are not FPS.
D2000ms with keepalive still produces no visible player movement; earlier W
coincides with initial spawn and is not movement proof. Other avatars continue
to update. Retain optimized build-dir explicitly. Next isolate gameplay-key
consumption; allocator/mutex/TLS and copies remain profiling leads. Rendering
and physical-PS4 acceptance remain incomplete.

## 2026-10-30: optimised ABI fixes and confirmed CPU texture cap

Next native tests should explicitly use --build-dir build/orbis-loader-opt.
Its RelWithDebInfo candidate has -O2/-g; build/orbis-loader artifacts remain the
older unoptimised control. No global default/cache was silently switched.

runtime/OPTIMIZED_NATIVE.md records CPU perf samples and two optimised-runtime
fixes: protect locale wide loops from SDK wcslen lowering; keep math operations
inside MXCSR changes with strict FP semantics. Existing native mutex controls
fail before/pass after; looper, Activity, TLS, wide-memory and GPU suites pass.
All86 host tests pass. GPU final run-17xvqqy6 includes real512MiB CPU storage,
boundary rejection and full direct-memory/accounting release.

The optimised real run-o7wr6nyf identifies the old intermittent OOM exactly:
CPU budget256MiB, resident264492008, requested5592404 (1024x1024 ETC2/EAC,
11mips). A separate512MiB CPU-texture budget now admits expanded RGBA mirrors;
GPU/cache/renderbuffer budgets are unchanged. See graphics/CPU_TEXTURE_BUDGET.md.
Final run-2qcw8evs completes600s, normal exit 0, cleanup complete,675 presentations
and18 input events, no VUID/crash/storage rejection. One clean repeat is not
broad stability proof. World/avatar/Settings render; W movement still unverified.

Next measured performance direction: surface tiled addressing and mip packing
remain heavy in CPU samples, alongside allocator and mutex work. Sample shares
are NOT wall time/FPS. Avoid arbitrary shader changes or another key mapping
guess; compare the existing native surface-coordinate reference when optimising
uploads. Donor libraries/sources remain unchanged. Physical PS4 untested.

## 2026-10-30: keepalive comparison and intermittent texture OOM

See runtime/GAMEPLAY_KEYS.md under ports/orbis. Held-key zero-delta pointer
keepalive is now an opt-in control (--key-keepalive), default off. W2000ms
with/without produces no clear movement improvement in run-hza0_s7s. That run
later exits133 with OutOfMemoryGraphics at glTexStorage2D; storage rejection
reporting now distinguishes budget/revision from allocator exhaustion. Limits
are unchanged. Repeat run-eu4gs853 completes600s, exit 0/cleanup,605 presentations
and18 input events; no OOM reproduced. Do not call the memory failure fixed.
Settings shows UI navigation Off; the built-in overlay reads CPU1328.14ms in
one sample, so next profile frame work rather than guessing another key table.
GPU run-vr29l5om passes,86 host tests pass, release build passes. Parallel Rust
suite has an updater test failure that passes alone; full serial1885 pass/38
ignored. Movement and physical PS4 remain unverified.

## 2026-10-30: bounded gameplay key diagnostics

See ports/orbis/runtime/GAMEPLAY_KEYS.md. Native platform keyboard callback now
has host-verified evdev down/up delivery and guest-owned timed release. The
controller supports W/A/S/D/Space/Escape and rejects completed runs. Observation
bounds are600s/720s timeout, defaults unchanged. Host activity/input tests2/2 pass.
Real Escape opens/closes the menu. run-9mja9uye shows the textured avatar/world,
but W/D have no clear visual displacement; later avatar disappearance after a
click/W is ambiguous. Movement is NOT verified; diagnostic input is not a full
pad mapping. Next: distinguish game control locking/input from slow simulation.
Fresh evidence is build/movement-before.png and movement-after-*.png.
Final600s result: normal exit 0, cleanup complete,533 presentations/22 input events.

## 2026-10-30: culling and textured joined world

See ports/orbis/graphics/CULLING.md. Culling now reaches GNM at bind/restore;
pipeline winding accounts for the offscreen negative viewport versus VideoOut.
Native before control run-fvzaecox fails, final run-joytlv1o passes the entire
GPU suite. Real run-2dud4c09 completes600s, normal exit 0, cleanup complete,
471 presentations and13 input events. Fresh frames show sky, ground textures,
grass and zoo buildings; menu/Resume respond. No culling/draw errors in the
rearmed trace, no VUID/RBXCRASH/allocation rejection found. Remaining defects:
slow rendering, malformed/incomplete models/lighting, texture LOD bounds and
cloud MRT. No physical PS4 or complete playable app claim.

## 2026-10-30: ETC2 RGB and EAC-alpha mip uploads

See ports/orbis/graphics/ETC2.md. Immutable2D storage/subimage uploads now decode
0x9274/0x9278 through the pinned ISC detex subset. All five colour modes match
8192 synthetic GLES3 GPU reference blocks; final UBSan and repeat pass with
explicit linear colour control. Native control fails before (run-wo30f9zu),
passes after; final run-5ywhipl0 passes the complete GPU fixture and cleanup.

Real run-jcc4d8bf joins at116.9s, records199 successful compressed uploads with
no upload errors, and no failing draws in the rearmed trace. Fresh captures show
the textured Make a Zoo loading screen. Loading completion is NOT established.
The300s observation completes by runner termination -15. Next observed graphics
errors: culling enable, MIN/MAX_LOD and MAX_LEVEL parameters. Cloud MRT remains.
Do not run GPU probes concurrently: run-0wdzw0zc fails in host vkCreateDevice
before guest startup while another emulator is active. Physical PS4 unverified.

## 2026-10-30: cube-copy GPU control and real-client progress

Cube-face glCopyTexSubImage2D now supports allocated base/mip storage in RGBA8
and RGB10_A2. Matching packed formats preserve all 10 bits; crossing formats
converts normalised components. Readback is synchronous and may be expensive.
Native before control run-nvu6lcs2 fails; final run-4gl5ncgv passes the complete
GPU fixture with Vulkan validation, including six faces, mip3, 257/513/769 colour
components, display orientation and bounds/read-draw binding checks.

The first real replay run-qq6hpm_t (RGBA8 only) completes 300 s with exit 0 and
cleanup, but reveals actual RGB10_A2 cube copies. Final run-h5go029n joins at 56.6 s;
initial trace records 71 successful cube copies, zero copy errors. Fresh capture:
build/cube-copy-packed-joined.png. It still has black terrain/sky and incomplete
materials. ETC2/EAC allocations (0x9278) and the cloud MRT output remain open.
Final run passes its 240 s observation, with runner termination -15 and cleanup
complete; last observation is 445 presentations and 13 input events. The
rearmed trace totals 82 successful cube copies with zero copy errors. Menu and
Resume are responsive. No VUID, RBXCRASH or allocation rejection was found.
Physical PS4 and stable complete gameplay remain unverified.

## 2026-10-30: short UBO ranges restore visible scene objects

Run-0x3_bt20 isolates the missing draws: an8176-byte declared uniform block is
bound to256/512/1024-byte slices of a real128KiB buffer. Replace whole-block
rejection with bounded prefix copy plus zero padding in the GPU snapshot.
Missing/mapped buffers and out-of-buffer offsets remain errors. This is a
specified bridge choice for otherwise undefined GLES short backing, not portable
application semantics. Native control run-6f_b1loa fails before; run-b9h6wjrm
passes after, including canaries outside the bound range and full GPU regression.

Real run-auodo1lr passes its300s observation with normal exit 0/cleanup complete.
Fresh build/short-ubo-joined.png shows grass, trees, animals and zoo buildings;
terrain/sky remain black. No allocation rejection, RBXCRASH or VUID found.
GL trace rearm is verified via /data/cordial-gl-trace-reset; new records preserve
old log contents and remain bounded. See graphics/SHADER_JOIN.md.

Gaps at this checkpoint (cube copies are addressed above):
glTexStorage2D internalformat0x9278 (RGBA8 ETC2/EAC) rejects
with GL_INVALID_ENUM, leaving zero-sized textures used by later draws; cube-face
glCopyTexSubImage2D also rejects targets0x8515..0x851a. Only cloud MRT output1
still fails startup compilation in the opt-in integer dialect. Do not claim
complete rendering or physical PS4 readiness. All test sessions have finished.

## 2026-10-30: joined shader gaps, reflection and descriptor capacity

See ports/orbis/graphics/SHADER_JOIN.md. Sixteen samplers (including cube slot15),
gl_PointSize on triangle shaders, and 512-element default uniform arrays pass
native GPU tests. Final descriptors use default UBOs0/1, named UBOs2..15,
samplers16..31, with 16 indexed GL UBO bindings. The private compiler/driver
adaptations agree; donor sources remain unchanged. Final native run-iza_umu5
passes 40 independent render targets, 14 distinct UBO ranges plus 16 textures,
and signed/unsigned scalar/vector arithmetic. 86 host tests also pass.

Removed the obsolete bridge reflection overrides: they reported cube as 2D,
misclassified other types and used the wrong dynamic program-table bound.
The public-dispatch regression fails before (run-1xy_0xz0), passes after
(run-cr2qlv_s). Real strict run-rapwn88g completes its 300s observation with
normal exit 0, joined HUD/partial geometry, menu/resume input and 716 presents.
That is one responsive run, not complete rendering or repeated stability proof.

The clear crash in run-jubxbszf was the 32-target inventory, not byte exhaustion;
metadata now permits128, with lazy allocation. Integer compatibility is a separate
explicit experiment: --client-gl-diagnostic gles3-integer-conversions promotes
ES300 to ES310 + GL_EXT_shader_implicit_conversions before full validation.
Default gles3 remains strict. This is a language change, not general ES310 support.

Real dialect run-d4caao1q exposed a seventh UBO and the 128MiB upload ceiling.
Final map permits14 named blocks; upload byte/page ceilings are256MiB/256.
Current run-q0037qi6 (build/shader-ubo14-real.log) has only one startup compiler
failure: CloudsReprojectFilterFS needs a second vec2 colour output. It enters
play and creates a Replicator at88.9s. The 300s observation passes with cleanup
complete (runner termination -15); fresh capture shows HUD and sparse geometry,
still mostly black. No allocation rejection/RBXCRASH/VUID found.
Full MRT remains unimplemented. Never drop the second output to hide that error.
Physical PS4 and installable PKG remain unverified.

## 2026-10-30: identity comparison passes the 524 stopping point

See ports/orbis/runtime/CORDIAL_IDENTITY.md. Opt-in replay of Linux Cordial's
JNI identity values, with API33, reaches a real Zoo Tycoon server in
run-yx_k58rj: Entered play session, Replicator, assigned peer ID. The default
profile still has its original fields. 86 host tests pass. No per-field causal
claim; the comparison changes a group of values at the user's request.
Next failure: OutOfMemoryGraphics at glAttachShader, actually the preceding
CreateProgram exhausting PS4GL's fixed 128-program table. Program metadata
now grows on demand up to 4096, preserving names/GPU resources through teardown.
Native regressions run-h9v4jmeo and run-0l0jkmlh pass. Real run-miowsuqm
joins again and captures HUD plus partial 3D geometry, then hits the 64 MiB
frame-payload budget. The 128 MiB retest run-0v5he9zb joins and responds to menu input, then aborts
about 86 seconds after joining at glClearBufferfv (not the old budget check).
Native final regression run-gxwbyg5u passes. See
ports/orbis/graphics/PROGRAM_GROWTH.md; not stable/playable gameplay proof.

## 2026-10-30: Linux Cordial control reaches actual gameplay

Normal Linux target/release/cordial-run, same absolute candidate-0.apk and
libroblox.so paths as Orbis, separate orbis-join-control profile, X11/Vulkan,
CORDIAL_DEV_CONTROL=1 and --host-libc --game-activity --run 300 successfully
reached Home, ExperienceDetail and an actual joined 3D experience after user
login. Evidence: build/cordial-join-control-x11.log reports joining and joined
place 108882317917336; MCP screenshot build/linux-control.png shows the player
in the horse game. MCP info sampled 7974 presents and a reported median 60 FPS / p95 19.6ms.
This is not a controlled gameplay FPS benchmark (input was not measured).
User also confirms games can start. --host-libc is a diagnostic ABI compromise,
not a claim that the plain Linux loader works (plain run failed missing system).
Wayland/Vulkan stopped presenting after two frames; GLES reached Landing but
Vulkan-only MCP capture could not show it. X11/Vulkan is the working control.

Orbis run-jrd2y_p1 still showed 524 after fresh Quick Sign-in with an initially
empty separate private session directory; restored disk state alone therefore
does not explain the denial. Do not copy or log secret session data. The same
APK can join on this host in Linux, so compare the Orbis platform/auth/network
boundaries against this control; no causal adapter defect or fix established
yet. For a strict per-experience comparison, use the same place in both runs.
This is Linux gameplay evidence, not shadPS4 or physical PS4 gameplay proof.

## 2026-10-30: memory pressure fixes and repeated joins

See ports/orbis/runtime/MEMORY_REJOIN.md. Fixed a reproducible JNI dispatch
local-reference leak (4096 calls leaked 4096 refs before; stable after). Native
large malloc chunks now have tracked direct backing, full release on free and
musl's copy/free realloc fallback. Most importantly, madvise DONTNEED/FREE on
fully direct guest ranges no longer migrates them into the flexible pool.
DONTNEED zeroes in place with restored access rights; FREE retains backing until
unmap. General MAP_FIXED and mixed-range discard still use their prior paths.

86 host tests pass. Native JNI run-uaghj9bv, large allocation/free/realloc
run-qvwk3c9r, and direct discard run-hhlegvar pass. The new discard assertion
failed before the fix in run-w4xjk0d2. JNI-only run-6u05zff3 and JNI+large-native
run-jjx732d7 still exhausted flexible memory: these controls matter.

Combined real client run-pdgiffba successfully reached a 524 dialog for Steal
An Egg, returned Home, attempted Zoo Tycoon, reached another 524 dialog and
returned Home again with fresh frame captures. A third attempt (Spot and Mark)
also returned a 524 dialog and then Home. All three opened FMOD; zero flexible
OOM, access violations, uncaught termination or VUID messages observed.
Join authorization error 524 remains; no gameplay
or physical PS4 proof. Keep authentication material private.

## 2026-10-30: FMOD worker identified; real PCM output now opens on Play

RTTI in the saved worker core identifies Soundscape::FmodManagerImpl. Added
org/fmod/AudioDevice backed by existing SceAudioOut; bounded copied stereo/mono
PCM, real open result, propagated errors and tested close/reopen. Optional
MediaCodec decoding explicitly refuses init; no fake decoding. FMOD startup
previously aborted at the missing class. Diagnostic Build.VERSION.SDK_INT now
matches the already selected API 26/33 profile, per VM.

86 host tests and native FMOD JNI run-nkx45prs pass (including silent real
emulated output). Real Play run-u5yu583i reaches AudioDevice(2,48000,512,4),
result 0. Previous PC0x20371e503/read0x11600 does not recur in this observation.
A later frame capture times out despite advancing presentation counters:
NOT gameplay proof; subsequent loading freeze remains. See
ports/orbis/runtime/FMOD_AUDIO.md for intermediate controls and next diagnostic.
The longer run later aborts with uncaught std::bad_alloc on cordial-guest,
PC0x65729e, PID3965996. Saved core resolves allocation to libjnivm localframe
vector growth in ToJNIType<Class>/GetObjectClass/CallMethod. Source shows an
unreleased temporary class reference in internal/method.cpp virtual dispatch.
Next reproduce bounded repeated-call growth and fix ownership without clearing
client references. See build/fmod3-core.log; core is local via coredumpctl.
Live ptrace is restricted; no host policy change or engine patch is needed.

## 2026-10-30: worker TLS-key hypothesis tested, no adapter mismatch observed

Added opt-in --client-tls-trace; see runtime/TLS_WORKER_TRACE.md. Get transitions
are tracked per key/thread; successful sets are compared with immediate native
readback. Logs contain metadata/non-null bits only and preserve errno. Native
mutex fixture run-tngrxgvs and all 85 host tests pass with tracing active.

Real client run-8prz1epr: Home/details/Play, all 81 shader links succeed, then
same PC0x20371e503/read0x11600. 681 TLS events cover 13 key creations, 350 sets
(all matching readback), 318 get observations, no recorded errors or limit hits.
Worker A/B key1 remains nonnull with no observed later transition. The supplied
ELF has no PT_TLS segment or imported emutls/tls_get_addr helpers. This does not
validate internal object contents/lifetimes or identify the task. No causal
fix found; avoid treating this as proof that all TLS is correct. Next investigate
native task initialisation/lifetime with a discriminating boundary test.

## 2026-10-30: remaining observed shader-link failure fixed; worker persists

The latest fault dump (run-5lhvupx2, PID3817416) confirms RDI=0 and the same
Android stack as the earlier worker crash. At that point the task was unknown; later RTTI identifies FmodManagerImpl (see above).
A separate concrete gap was isolated: program45 declares five distinct std140
blocks across its two stages, exceeding the bridge's combined limit of four.

The final limit is six, shared by compiler/runtime and using descriptor bindings
10..15 within the unchanged donor guard. Eight was experimentally rejected by
the driver's descriptor layout limit and is NOT enabled. Native GPU suite
run-2secr88n passes, including thirteen independent six-block pixel checks, with
zero Vulkan VUIDs/errors. Exact saved shader pair fails on old code
(run-hmvdza2k), passes on final code (run-174g20bp). All 85 host tests pass.
See graphics/UNIFORM_BLOCKS.md. Private failed-link source capture is bounded
and stays ignored; no proprietary source or crash dump is committed.

Real-client run-86iivnqs: Home/details/Play, 81/81 shader links succeed, experience
start count 1, then SAME PC0x20371e503/read0x11600 worker fault. This is a real
graphics fix but not a crash fix. Continue native worker task attribution with
shader-link rejection no longer present in this observed run. No game-world or
physical-console acceptance.

## 2026-10-30: cached JNI invocation boundary verified through Play

Added opt-in --client-jni-call-trace; see runtime/JNI_WORKER_TRACE.md. All virtual
and static method return types and variadic/V/A forms are paired with enter/exit
records, opaque method IDs, thread/caller and non-consuming exception status.
No argument/return contents logged. Nonvirtual calls/constructors are not traced.
Host/native builds and the new forwarding/errno/exception/limit test pass; all
85 host tests pass, with dedicated test rerun after exception reporting was added.

run-kqj_xvjz and final run-5lhvupx2 both reach Home/details/Play then the old
Worker A PC0x20371e503/read0x11600 fault. In the final run all 245 invocations
have paired exits. Worker A's getAllocatableBytes calls and Worker B's
onExperienceStart return without a pending exception. Final findClass on
cordial-guest raises the known DeviceUtils exception (identified by the existing
emulator message). No causal fix established. The fault is outside the wrapped
method calls; earlier effects and untraced entry points remain possible.
Next: follow Worker A native task/stack after callbacks, without assigning an
internal object/task identity from a nearest exported symbol.

## 2026-10-30: JNI lookup thread attribution narrows the worker investigation

See ports/orbis/runtime/JNI_WORKER_TRACE.md. The existing probe now records
bounded JNI lookup metadata including static methods, thread and caller, without
arguments or object contents. Host/native builds and four relevant host tests
pass. Instrumented run-6cxi8lwe reproduces Home/details/Play and the old worker
fault. All 260 lookups are on Main, cordial-guest or Worker B; none on the
faulting Worker A. ActivityThread/SharedPreferences misses precede Home on
cordial-guest. The final lookup resolves onExperienceStart on Worker B and the
callback counter advances to 1. No new failed lookup appears after Play.

These are lookup observations, not cached-method invocation tracing. Immediate
callers are common JNI wrappers and do not yet identify the worker task. No
causal fix or game-world acceptance. Continue task/invocation attribution after
the launch notification; do not equate early missing framework calls with the
null-pointer cause. Vulkan validation records zero VUIDs/errors in this run.

## 2026-10-30: storage JNI receiver corrected; worker fault persists

LocalStorageManager.initStorageManagerNativeV3 is an instance native method,
but the Orbis boundary passed its class as the receiver. The actual supplied
APK declaration has access flags 0x112 (no ACC_STATIC); getAllocatableBytes has
flags 0x11. Only declarations were inspected. Upstream init_params.cpp already
has the corresponding receiver correction. The boundary now retains a real
LocalStorageManager instance and registers getAllocatableBytes()J against the
existing audited statvfs adapter. The SDK statvfs stub cannot provide this data.
The result measures filesystem available bytes, not Android cache reclamation
or guaranteed space reservation; failures remain errors, errno is preserved,
and multiplication saturates at the jlong limit.

The activity fixture now rejects a class receiver and dispatches the free-space
callback. Negative control failed with fixture=213 before the runtime correction.
All 84 host tests pass; native activity_probe run-4xuzt5sl passes. The narrower
fixture exposed an archive dependency: event_counter calls guest_mutex runtime
providers. CMake now declares that dependency so the static cycle is rescanned.

Real client run-z6h1t5_l reaches authenticated Home and populated game details.
The previous missing getAllocatableBytes warning disappears; the storage DB
already existed before this change, so its presence is not new evidence.
Follow-up run-6ypxkwxg reaches Home/details, consumes Play, reports experience
start count 1, then repeats PC0x20371e503/read0x11600. Zero VUIDs/validation errors
recorded. No game-world or physical-PS4 acceptance. The storage correction does
not resolve the worker fault. Standalone Orbis probes have no Cordial MCP
endpoint, so these checks use the existing runner/native controller.

Local evidence: build/storage-receiver-{control,tests,native-test}.log and
build/storage-receiver-play-run.log. Private runtime artifacts remain ignored.
Next: attribute the failing worker task during datamodel startup; investigate
remaining Android framework gaps only with real semantics and discriminating
checks. Do not infer causation from a missing-method warning alone. The earlier
sporadic emulator/Nvidia teardown failure remains separately unresolved.

## 2026-10-30: page-watch correction verified and enabled

The previous watcher candidate is now component-verified: compile the actual
PageManager against the isolated adapters in ports/orbis/emulator/page-watch-test.
Original code produces EACCES while removing nested watchers spanning a readonly
shared-file hole; corrected code restores both GPU intervals and preserves the
file's protection/data. The clean public fork branch also passes this test.
shadPS4 commit809379e8 is pushed on fix/gpu-watch-mapped-ranges (base e3ce810f),
with only the page-manager fix and standalone test. Not merged into fork main.

Added run-emulator.py --vulkan-validation. Actual Khronos layer activation is
confirmed in logs. Original run-oobeix9b and corrected run-8rxh7va6 both pass the
full GPU suite with zero VUIDs/validation errors. This does not explain away the
prior Nvidia teardown failure; keep that separate unresolved observation.

Corrected default verifier restored from the retained candidate, SHA256
63cd409b93772b2305781bdaab43b3643a5a79021b5da2c45355eefd053e4911. Its source has the
page-manager patch applied; unrelated dirty files preserved. Original rollback
is shadps4-before-watch-range, hash in emulator/GPU_WATCH_RANGES.md.

Real client with validation run-8my_95ce: authenticated Home, populated Steal An
Egg details, Play consumed and experience start count1, then old worker fault
PC0x20371e503/read0x11600. No VUIDs or validation errors recorded. No game-world
acceptance. The bounded emulator correction does not fix this separate worker
failure. Next worker investigation remains task/callback attribution during
experience/datamodel startup, without guessing internal object identities.

## 2026-10-30: EGL transition verified; separate watcher candidate rolled back

See ports/orbis/graphics/EGL_TRANSITION_TRACE.md. Opt-in GL diagnostics now trace
EGL lifecycle without consuming errors. run-qcfqh2h3 reaches details and Play:
old context/surface unbound/deleted, display terminated, new context/surface
created/bound; all fourteen lifecycle events succeed on the owner. Old worker
PC0x20371e503/read0x11600 still follows. Old saved core confirms null base pointer;
no internal object identity established. No world/gameplay acceptance.

Separate run-tnpqvf6j crashes inside emulator PageManager protection during
readonly file munmap (EACCES). Experimental GPU-range clipping patch is saved in
ports/orbis/emulator/, but NOT enabled in the default verifier or public fork.
Candidate full GPU run25yahtsz failed in Nvidia/BufferCache::JoinOverlap teardown;
repeat run7hurmyw2 passed. Original verifier passed both controls. Readonly-file
probe baoln2tl passes on candidate. See emulator/GPU_WATCH_RANGES.md for exact
runs/hashes. Default binary/source page-manager change restored; all unrelated
dirty emulator source preserved. Candidate binary retained separately.

Native EGL probe gcc7j2o9 passes with trace active. Next worker investigation:
correlate its task/callback with datamodel replacement; rejected EGL ownership
is not observed in the crashing transition. Next watcher investigation requires
a deterministic EACCES reproducer and resolution of mixed shutdown results.

## 2026-10-30: worker crash reproduced with file-boundary trace

Opt-in `--client-file-trace` added; see ports/orbis/runtime/FILE_TRACE.md for
coverage/privacy/limits. Run-gmnpmv0l used saved login and native pointer control:
populated Home -> Steal An Egg details -> Play -> start_notifications=1.
Engine reaches experience datamodel initialization/replacement and new RenderView.
Same PC0x20371e503/read0x11600 now faults on Worker A (previously B).
No causative short-read/file error identified. Missing proc files also occur on
Home; DeviceUtils absence is already documented upstream and confirmed absent
from current APK declarations. Neither warning justifies a fabricated stub.

Validation: 84/84 host tests; native block_io_probe run-x7ye52rm PASS with trace
active and guest/native errno/data/position/EOF checks. Effective epoll close
trace added after the real-client run. All temporary emulator sessions ended.
No game world or physical PS4 verification. Next: correlate worker task execution
with the datamodel/view transition; worker crash remains unresolved.

## 2026-10-29: bounded framebuffer blit and autonomous start attempt

Native GPU blit support added after run-pb61iyai render-thread PC0. Lookup log
showed glBlitFramebuffer/EXT missing, and public ABI registers/stack matched a
383x216 COLOR/NEAREST copy. No client disassembly/patching. See
ports/orbis/graphics/FRAMEBUFFER_BLIT.md for bounded support and failing controls.
GPU scratch publication fixes stale partial destination writes in shadPS4;
run-1_i51i2_ and extended run-dy1qj1vs pass the full integer_vertex_probe.
Final checkpoint run-d46mfrcx also passes the complete native suite; all84 host
tests pass. Physical PS4 remains untested. Scaling/depth/stencil and
other explicitly unsupported blits return errors; no full GLES3 claim.

Control now supports native wheel events. run-6nhm73df: scroll down, open Steal
An Egg, observe populated details, click Play. Engine reports
EXPERIENCE start_notifications=1 loaded_notifications=1 then same Worker B
PC0x20371e503/read0x11600. loaded=1 was already present on Home; no loaded game
world established. This is a real start attempt without user input or sign-in.
Neither follow-up client run used blit, so PC0 path removal is not client-proven.

Cache flag experiments run-5c9txat2 and run-_rv3zcej did not fix the old worker
fault. JNI flag getter results were identical in normal/experimental runs;
interpretation as verified override readback was withdrawn and temporary getter
instrumentation removed. No production client settings changed. See
runtime/CLIENT_CONTROL.md for evidence. Private core alternate-game-null.core
and symbolic logs remain ignored0600; never upload session or core contents.
Next work: trace the persistent worker failure after the observed start event;
do not call it merely slow loading or claim the entire crash is fixed.

## 2026-10-29: autonomous details/Play reproduction

Session fix56cf6d6 pushed. Added opt-in --client-control and control-client.py;
standalone Orbis lacks the Cordial MCP endpoint, so this uses our platform input
and GPU readback. See runtime/CLIENT_CONTROL.md for exact commands and evidence.
run-7k6a_ove reaches populated Home and My Small Business details, then crashes
before Play input is consumed. run-bnxscjc6 dispatches details and Play clicks
with shorter delay, captures pointer over Play, then hits the same worker fault:
PC0x20371e503 read0x11600. No experience-start/game-join confirmation in either.
Late mip-bias programs77/78 link successfully in the first run. These are not
playable gameplay results. Cookies remain private; no new manual login needed.
Logs: build/client-control-run.log and build/client-control-join-run.log.
No further identical relaunch: inspect this reproducible worker failure next.

## 2026-10-29 evening: authenticated restart fixed

Real sign-in captured in run-n02mwpeg; session files remain private outside Git.
Initial restart run-n0g5n3fa and traced control run-707_nto7 remained on Landing
although cookies and identity mirrors restored. Existing docs/design/sign-in.md
section9.4 identified the missing nativeSetUserId(String) call and required order.
Session restore now runs after AppBridge init and before Lua AppDM start, and
supplies the native user as well as cookies. run-g3jisuoz reached Startup, Home,
RootSwitchNavigator and DID_LOG_IN without manual login. All84 host tests pass.
Visible second restart run-jqn18cc8: Home and DID_LOG_IN again; user confirmed
success. Runner: build/session-native-user-visible.log (five-minute run).
This fixes authenticated startup only; the earlier worker crash remains unresolved.
No tokens, identities or cookies were printed or committed. Standalone Orbis has
no Cordial MCP endpoint; used the existing runner and exported platform JNI APIs.

## 2026-10-29: experience-start attempt and persistent session candidate

User reports first attempted game loading. run-j6z4yp7p confirms invocation of
NativeHelper.gameActivity_onExperienceStart (currently missing), followed by the
same worker access violation PC0x20371e503 reading0x11600. Process exits-5: it was
not merely loading slowly. This is an experience-start attempt, not proven
playable gameplay. Earlier failures were only on the details page.

At the user's request, native session persistence is now implemented separately
from crash work. See runtime/SESSION.md. play-web.sh/play-input.sh enable the
private stable store under ~/.local/state/robdux-ps4/session (XDG_STATE_HOME wins).
Snapshots are periodic, identity and cookies restored before StartAppParams, and
logout clears the store. No browser credential extraction. Actual authentication
restart is now verified by run-g3jisuoz; see the evening update above.

Validation:84 host tests; native empty-store run-ppe2jmn_, test-cookie restore
run-dp96md31 and subsequent restart run-54ii8h03 PASS. Setter readback verifies
stored pairs, not just call return. Real snapshot files were0600. Fixture data
stays in ignored build/session-boundary-fixture and must not seed the user store.
Use the same private store on subsequent runs; no new sign-in should be needed
while the session remains valid. Do not dump identity or session contents.

## Latest crash: two late mip-bias shaders fixed and replayed without login

run-5aezvh5z still hits worker fault PC0x20371e503 reading0x11600. Dedicated
link history now captures programs74/75 failing with PSBC unsupported resource.
Their own bridge-owned saved GLSL sources use texture with explicit mip bias.
Extracted read-only from local core build/details-link-crash.core (0600) using
matching native ELF/global layout, not engine disassembly or execution.
Source/core artifacts stay local and ignored. Do not upload them.

The independent bias fixture reproduces old-guard failure run-zq92lrb2. Enabling
bounded2D float fragment txb in the existing RADV/ACO path passes five bias mip
readbacks plus the complete prior GPU suite, run-8_4lq8q6. Actual shader pairs
replay through new shader_pair_probe: run-cavj8vic and run-qnt852lx both PASS.
See graphics/TEXTURE_GRADIENTS.md for scope, CLI and evidence. No authenticated
retry opened; worker crash causality/recovery remains UNPROVEN. Do not treat
these compiler fixes as proof of a stable details page or gameplay.

## Latest manual trial still faults; link tracing now survives general trace cap

run-sjr43fdw after38faf06 again faults at PC0x20371e503 reading0x11600.
Last observer666 presentations/68 input events, native arena131072000 bytes.
All recorded links succeed, BUT the detailed GL trace reaches262144 records
before the fault. Absence of later link failures is not established.

A separate bounded cordial-program-links.log now retains up to4096 link events
independently of routine GL tracing and marks its own limit. No program/error
state is changed. Control run-21jrcggn deliberately lowered only the general
trace cap to16: it reaches TRACE_LIMIT while42 link events are still recorded
in the separate log; startup observation passes. The normal262144 limit was
restored and client_probe rebuilt before delivery. No crash fix is claimed.

A private copy of the client's previous activity state in build/details-state-replay
was tested without input: authentication was not restored (authenticated endpoint
401), startup completes, so this does not reproduce the details-page crash.
Original profile untouched; no browser credentials inspected. Native Orbis has
no MCP endpoint; existing runner and bounded isolated replay used.

Next trial requires user sign-in and the same details-page action. Compare the
separate link history with native Vulkan failures and the worker fault; do not
claim the now-fixed textureGrad gap explains the crash.

## Explicit texture gradients corrected

The previously rejected startup program1 is now linked successfully in
run-8efyf1r8: same vertex65745/fragment65905, linked=1. No native PSBC failure
in this startup run; observation completes. This does NOT establish recovery
from the authenticated details-page worker crash.

Numeric tracing run-00k22m6x identified nir_texop_txd for float non-array2D
fragment sampling. The existing RADV/ACO path implements it; the bounded guard
now admits just that case. Independent textureGrad fixture fails with the old
guard (run-qdxe4tlb), then passes eight GPU mip-selection readbacks plus the
full existing suite (run-l1vwwki8). See graphics/TEXTURE_GRADIENTS.md. Other
resource guards remain. The donor compiler/emulator fork is unchanged.

Next manual trial: Quick Sign-in, open the same details page before Play;
inspect worker fault and PROGRAM_LINK outcomes separately. No physical PS4
or gameplay acceptance. Existing standalone runner used; no native MCP endpoint.

## Latest freeze after shared-file fix: still unresolved

User reports another freeze in run-ocdnkgjn (2a2e3f3). Shared file mappings now
succeed in HttpClient/apAssetCacheR, including16433152 bytes; worker B still
faults at PC0x20371e503 reading0x11600. Last observation382 presentations,
102 input events, arena backing128974848. No observed allocation exhaustion.
The file-mapping correction did NOT fix the details-page crash.

Link diagnostics previously only showed GL error, which is insufficient:
link failure can legitimately leave GL error zero. PROGRAM_LINK now records
actual linked status, stage IDs and the existing info log without consuming GL
errors. The native importer identifies its rejection phase and preserves that
reason through glLinkProgram. A previously uninitialised VkResult on the
uniform-block cleanup path now defaults to an explicit failure.

Unauthenticated control run-5d1funrk identifies program1 rejected on native
import while later programs link. Refined run-s_q6dy4m narrows program1 to
creation of the graphics pipeline: the vertex shader compiles; the fragment
shader returns PSBC_RESULT_UNSUPPORTED_RESOURCE (7). Both runs reach observation
completion; neither exercises the authenticated details-page crash. This is a
reproducible compiler boundary, not proof of the worker crash cause. Next step:
reduce that unsupported-resource case into an independent shader fixture before
changing the PSBC resource checks. Preserve those checks until implemented.

Validation after tracing: host82/82, native full GPU run-bn7xoau6 PASS. Standalone
Orbis has no MCP endpoint; existing runner used. No new manual trial launched.

## Latest candidate: shared cache-file mappings

The new user freeze is run-fc8ktw32: same worker fault PC0x20371e503 reading
0x11600. No observed OOM; last arena backing121634816 and589 presentations.
Boundary logs now show real read-only shared cache-file mmap requests rejected
ENOTSUP. The runtime implements that narrow path with real native mappings,
retains file identity through region splits and rejects unsupported mutations.
See ports/orbis/runtime/FILE_MAPPING.md for scope and control evidence.

A native fixture uncovered a separate emulator permission bug: restoring READ
also requested WRITE for an O_RDONLY file, asserting EACCES. The verified local
emulator now includes readonly-protection-e3ce810.patch (tracked separately
under ports/orbis/emulator). The newer public shad fork is not updated by this
change; do not mistake its binary for the tested local verifier.

Validation: host82/82; native file_mapping_probe run-l7jbfp6r PASS; direct
mapping regression run-5dsk2rqb PASS; descriptors run-k0yewey0 PASS; full GPU
readbacks run-mcr1nfca PASS. Existing standalone runner used because native
Orbis has no Cordial MCP endpoint. No client binary modifications used.

The worker crash is NOT yet confirmed fixed. Next manual trial: Quick Sign-in,
Home then same game details page before Play. Inspect FILE mmap shared_read
and any remaining BOUNDARY events. No physical PS4/gameplay proof.

## Details-page candidate: narrow fragment outputs and boundary tracing

The access violation is still unconfirmed fixed. A concrete shader gap was
corrected: ES300 location0 fragment output now accepts float/vec2/vec3 as well
as vec4. Integer/matrix/array/multiple-output restrictions remain. Independent
native GPU readback run-zzsmv_ru passes all four widths and the full prior
pixel suite. Only written components are asserted; absent channels are not
invented. Replay of52 unique failed stage/hash sources from run-bhb4_00f now
compiles8 (all fragment);44 remain. These are compiler results, not a claim
that all client rendering or the worker crash is fixed.

Added bounded numeric boundary logs for rejected file/shared mmap and native
posix_fallocate failure, sampled first16 then powers of2. No paths, content,
credentials or false success results are logged. The storage behavior remains
unsupported as documented; errno contracts preserved. Native descriptors probe
run-1cm8owxg PASS; host81/81 PASS. The existing runner is used because the
standalone Orbis process has no Cordial MCP endpoint.

Next manual trial: Quick Sign-in, open the same game information page, no Play.
Compare with saved run-bhb4_00f and inspect BOUNDARY diagnostics if it faults.
This is a tested graphics correction plus discriminating diagnostics, not a
claimed complete crash fix.

## Current blocker: game details page, before Play (2026-10-28)

User explicitly clarifies: only one game tile appeared; clicking it partially
opened the game's information/details page, then froze. Play was NOT pressed
and gameplay was NOT started. Do not describe this as a game-launch crash.

run-bhb4_00f, client5b8e50a: no flexible-pool exhaustion, bad_alloc or graphics
allocation rejection in emulator log. Native arena backing stabilizes at
128974848 bytes in final observer samples. Last heartbeat453 presentations;
render thread continues to native frame920 near71s. Worker B faults reading
0x11600 at PC0x20371e503; shad SignalHandler aborts with SIGTRAP. This differs
from the preceding OOM failures; sustained memory stability is not yet proven.

Local private core: build/post-game-click.core (0600, ignored, contains process
memory and potentially session secrets; never commit/upload). GDB symbolic
unwind uses native client ELF bias0x400000 and Android module bias0x200780000.
It restores a chain of client frames but no named integration function at the
fault, so root cause is not established. No client disassembly/patching used.
Private stacks: build/post-game-click-resolved-stacks.log. Render thread was
inside draw_instances while Worker B faulted; a frozen GPU is not established.

Engine log also contains image decoding (zero header), unknown mesh-version,
unavailable shaders, and existing unsupported posix_fallocate errors. Their
causal relationship to the access violation is UNPROVEN. The existing storage
limitation is documented in runtime/FALLOCATE.md; do not replace it with a fake
allocation success. Local Sober corpus tools/sober-corpus/data/raw.jsonl is absent.

Next discriminating work: reproduce specifically opening the same game-details
page (no Play), correlate platform/storage/image boundaries around the worker
fault, and compare no-click Home control. Do not ask for repeated ordinary
restarts without new tracing or a tested change. No code fix for this fault
has been claimed or implemented in this diagnostic pass.

## Third homepage failure: native libc arena backing (2026-10-28)

run-l2pb_34t still exhausts flexible memory and terminates with uncaught
std::bad_alloc (emulator -5). The observer reaches558 presentations. No new
PS4GL allocation rejection was captured; HTTP/worker allocations also fail.
The native heap still used flexible mmap via existing native_heap.c. Log has
107 successful1MiB mappings on cordial-guest, consistent with arena expansion;
this count is allocation traffic, not proof of107MiB leaked/live storage.

Native __expand_heap now obtains real direct backing, zeroes it, and preserves
musl's original chunk/bin ownership. Failed map releases physical allocation;
failed preferred1MiB growth still retries exact size. Arenas are retained for
malloc reuse until process teardown, not individually released on free.
Large libc malloc's separate mmap path and guest MAP_FIXED mappings remain
flexible-backed. The native heap counter is now in the per-second observer.

run-b4i_8dzh native_heap_probe PASS:8192 calloc blocks of64KiB (512MiB), zero
checks/readback, free/repeat, realloc preservation and failed realloc keeping
old data. Both cycles use exactly537919488 bytes arena backing (no second-cycle
growth). Native cleanup complete. Host81/81 passes. Client startup retest and
next authenticated result are tracked in runtime/NATIVE_HEAP.md.

## Second homepage crash: snapshot records and pixel heaps (2026-10-28)

run-s_zdw6x_ also reaches Home and advances to 577 presentations before crash
around 120s. Exact failure is now `snapshot host allocation` with 128 records,
1,145,392 bytes queued payload,2MiB upload pages,61,567,588 texture bytes and
8,811,840 target bytes. Flexible memory available is 0; HttpClient and worker
allocations also fail. Draw scratch fallback alone did not solve total pressure.

Current follow-up moves snapshot list growth from libc realloc to paired
allocation/copy/free, preserving existing records on allocation failure.
Owned CPU texture base/mip stores, renderbuffer pixels, cube face slices,
compressed decode/atlas staging, copy rows and GPU-to-CPU texture capture use
the same direct-backed allocator. Record structs and shader compiler heaps
remain libc. Zeroed allocation explicitly preserves previous calloc semantics.
All texture ownership paths include gl_bridge.c's sync_texture callback.

Native fixtures verify 1024x1024 texture base/mips, corner GPU readback,
GPU-authored mip regeneration and complete backing release, plus queued draw
snapshot growth past 128 and preserved GPU pixels. See graphics/POST_LOGIN.md
for final run IDs. Real authenticated result still requires another manual run.

## Authenticated homepage reached; draw staging OOM follow-up (2026-10-28)

User's screenshot from run-46o43pjo shows authenticated Home, account UI and a
game tile, with many thumbnail placeholders. It is real partial rendering,
not proof of a completed homepage or gameplay. Run exits -5 after ~120 seconds:
PS4GL error505 line841 is draw_common's malloc for packed vertices/indices,
followed by RBXCRASH OutOfMemoryGraphics(glDrawElements). Flexible pool has only
0x4000 left; requests0x100000 and0x8000 fail. Presentations advance to400 before
crash, so this was not an indefinitely stalled login challenge.

Draw packing now uses the same paired direct-backed allocator as buffer stores.
Small allocations fall back to direct backing if libc malloc fails. The native
pressure fixture deliberately exhausts the flexible heap, validates a65535-byte
fallback/readback/free, then releases the pressure allocations. run-yd_mw_ef
passes this plus the512MiB/two-cycle tests. Independent sparse-index GPU test
forces >64KiB packing and checks pixel203 and scratch release.
Texture/compiler heaps still use libc and can remain a subsequent pressure
source. This change is not yet verified in the authenticated client.

## Post-login memory and shader corrections (2026-10-28)

User reports successful official Quick Sign-in, then an almost-correct page with
black center/crash. Run-f8b6diyr has actual flexible-memory allocation failures
(0xc18000, 0x170000, 0x3c000), GL_OUT_OF_MEMORY at map staging allocation, then
RBXCRASH OutOfMemoryGraphics; emulator exit -5. This is separate from password
challenge handoff. Credentials/session logs and captured client GLSL remain local.

Implemented direct-backed bulk GL buffer storage/map staging (>=64KiB), with
paired allocation/free, and lowered the existing opt-in guest anonymous direct
mapping threshold to 64KiB. Small allocations and texture/compiler heaps still
use libc; this is not proof that all memory pressure is resolved.

Shader bridge now supports 16 attributes, flat 32-bit integer varyings,
gl_FrontFacing and gl_FragDepth. Native compiler preserves flat metadata and
selects floating-point face encoding required by Mesa lowering. GL pipelines
request last provoking vertex and propagate front winding with the Y flip.
Two separate local verifier fixes implement flat P0 provoking semantics and
SPI_BARYC_CNTL face encoding. See graphics/POST_LOGIN.md under ports/orbis.

Verified: 81/81 host tests; native integer_vertex_probe run-k5c25rp2 (including
actual high-attribute, flat203, face green/red and depth pixels); native
shader_probe run-uqq8zcqk; buffer pressure run-h5py91n0 (512MiB, two release
cycles); direct mapping run-e9d9yugs. All native probes guest_pass and cleanup
complete. Exit -15 is runner cleanup after PASS, not an application crash.

Host replay now compiles 135/187 unique captured failed stage/hash shaders.
52 remain: 15 unsupported declarations (including scalar output), 17 interface
limits (including >8 samplers), 3 gl_PointSize, 17 mixed uint/int arithmetic.
Compile success alone is not native rendering proof. No captured shaders added
to Git; fixtures are independent.

NEXT: run ports/orbis/play-web.sh and have user approve official Quick Sign-in
again, then inspect actual post-login rendering, allocations and shader failures.
A stopped client's own saved appData replay (run-o471_3wj) returned to Sign In;
it did not restore authentication. No personal Firefox cookies were read.
No playable Roblox or physical PS4 result is established.

## Official Quick Sign-in trial prepared (2026-10-28)

Read upstream Cordial issue 83 and Mocktail issues 9/19 (including maintainers'
comments). They also report generic-challenge handoff failures; these are not
proof of the same cause here. Our saved completion envelopes in run-5_myyrya
and run-rledlm8u are proofofwork with nonempty redemptionToken/sessionId (values
not disclosed), not the empty Play Integrity token described in Mocktail 19.

Verified the actual engine-rendered Quick Sign-in button at approximately
(640,540) on the 1280x720 login page using isolated run-h7dow2ob. Its own-input
synthetic click only opened the ordinary login screen; no credentials or human
verification were automated. guest_pass and cleanup_complete true.
Official workflow: select Quick Sign-in in shad, then Settings -> Quick Login
on an already authenticated Roblox device; user enters the engine-displayed
code and approves the identified device. Roblox documents a five-minute code
lifetime. https://en.help.roblox.com/hc/en-us/articles/360056582012-Quick-Login

Launched a normal visible five-minute play-web.sh trial (runner output:
build/quick-login-manual.log). User must choose Quick Sign-in and approve it.
At that earlier checkpoint authentication was not yet verified. No cookies read from personal Firefox,
no client settings overrides or invented challenge responses added. The runner
rejects combining --client-pad with --client-input-click-test; the manual run
uses the normal pad path. Keep that validation intact.

## Latest manual stall and looper control (2026-10-28)

run-5_myyrya again forwarded challengePageLoaded/Parsed/Initialized/Completed;
all four JNI calls returned below 1 ms. Both post-completion stack samples show
Game:Main in poll_once. Crucially presentations KEEP INCREASING after completion
(607 -> 664 -> 690 -> 746 -> 805): this is not evidence of a global rendering
freeze. The second guest looper is actively polling in both samples.

At engine time 144.051 s, CreatorWarning says "Load generic challenge failed";
at 144.058 s WebView logs the completion envelope. Completion was dispatched
at browser session time 93.872 s (different clock origin). The event's native
return is still not proof of successful WebViewService handling. The failure's
cause remains unproven. Do not call it a mutex deadlock or CAPTCHA rejection.

Added metadata-only per-looper snapshots: poll/callback/timeout/error/wake
counters, registration/pending counts and requested timeout. No descriptors,
addresses or authentication payloads are emitted. Web-enabled probe reports
these every ten seconds. Registry removal is synchronized with snapshots and
thread-exit reference cleanup. Existing guest lifecycle probe now checks counters
and that snapshots vanish after each worker exits, in addition to FD cleanup.

Validation: 80/80 host tests passed; native client rebuilt. Isolated no-login
run-ekl0uygo passed with complete cleanup. Guest looper 2 already polls with
zero timeout ~400,000 times/sec in idle (2,577,311 -> 6,724,816 -> 10,685,378),
with zero callbacks/errors and one registration. Main looper 1 has two callbacks
and regular 50 ms waits. This baseline prevents mislabelling busy polling as a
login-only fault. No busy-loop backoff or authentication behavior was changed.

Engine-side HTTP errors were reviewed by status/host only: sign-in returns 403
before the challenge (expected challenge path); subsequent WebView failure has
no corresponding newly logged HTTP error. This does not prove networking sound.
Ordinary signed-out 401s, settings 403s and profiler fallocate errors are not
established causes. Next: correlate looper counts during a manual challenge and
inspect service event delivery/lifecycle, preserving the full-envelope contract.
No further manual attempt was launched in this follow-up.

## Debugger follow-up: completion still stalls (2026-10-28)

Manual run-rledlm8u reproduced the stall with challengeCompleted and four native
callback returns below 1 ms. Two thread snapshots were captured after completion;
their wait counts resemble the idle control and do NOT establish a deadlock.
The run finished with guest_pass and cleanup_complete true; those probe flags
mean orderly diagnostic completion, NOT successful authentication.

Added opt-in ports/orbis/trace-emulator.py parent-GDB wrapper. The standalone
Orbis probe has no Cordial MCP socket, so the Linux MCP cannot inspect it.
The wrapper needs no ptrace-policy change, captures argument-free stacks twice
following the real page event, resumes execution, and keeps logs private.
It loads our native ELF symbols at the eboot base reported by this run's shad log.
The ELF must be the same build as staged eboot (mtime guard only rejects newer
builds; this is not cryptographic identity validation). No client patching or
verification automation. Engine stdout in the private trace can still be sensitive.

CORDIAL_TRACE_FIXTURE=1 uses the probe's own startup marker, never submits an
authentication event. Symbol-enabled idle run-zyccohu8 passed and cleaned up;
our futex/epoll/poll_once/main frames now resolve. Android-library frames remain
unresolved, so complete guest unwinding is not yet established. Older baseline
run-ebp1mkz0 also passed. No authentication fix is claimed by this diagnostic tool.

Manual command: ports/orbis/play-web.sh --emulator ports/orbis/trace-emulator.py
Private debugger-stacks.log and debugger-status.json are under each run's
client_probe directory. Preserve the full JSON bridge contract; investigate
consumption of the event before guessing packet transformations or success ACKs.

## Completion follow-up: availability handler and initialization order (latest)

run-p5qmfyk0 (user reports correct credentials) sent challengeCompleted after
pageLoaded/parsed/initialized; the native call returned within 1 ms. The engine
still timed out and logged the same complete command to WebViewService at timeout.
No captcha 403 was recorded in that attempt. Do not equate JNI return with the
engine consuming completion, or close the window to pretend login succeeded.

Compared the existing vendored mocktail bridge and upstream commit 291a3a2
(ignored checkout build/mocktail-reference). Both install an availability request
handler and window subscriptions BEFORE initializeAndroidWebViewProtocol, because
the initializer can publish synchronously. Our preceding fix followed Cordial's
Linux ordering and omitted that handler. Corrected Orbis to register receivers
before initialization. Full JSON forwarding matches the reference; no guessed
payload unwrapping or broad completion acknowledgement was added.

RequestHandlerRaw.run returns the client-getter-named availability boolean based
on browser-ready in this explicit diagnostic mailbox. Without Firefox readiness
it returns false; this is transport availability, never authentication success.
Names come from getProtocolName/getIsAvailableId/getAvailableKey. The current APK
declares setRequestHandlerRaw(String,String,RequestHandlerRaw)V; the handler's
String->String run contract follows native/clipboard.cpp and mocktail's dispatcher.
Availability requests are counted as booleans only in browser-status.json.

Validation: host fixture asks during initializer execution, verifies false then
true after browser-ready, and tests missing-init rejection before subscriptions.
80/80 host tests pass (build/webbridge-availability-tests.log), plus nine Python
host cases. Rebuilt native client and ran shad+Firefox together on isolated Xvfb:
run-9tr4w6ha guest_pass=true, ten-second observation complete, cleanup complete.
No availability request occurred during idle startup (availability=[]), so real
challenge behavior remains unverified. A fresh manual valid-credential attempt
is still needed. No verification control was automated, no cookies transferred.

## Native WebView protocol initialization added

Comparing the Orbis bridge against cordial-runtime::webview::arm found an omitted
lifecycle call: initializeAndroidWebViewProtocol. The Linux implementation invokes
it before resolving getters/subscribing; Orbis only subscribed and sent callbacks.
Re-read the current candidate APK method/prototype tables (no implementation
inspection): initializeAndroidWebViewProtocol()V and
signalJavascriptCallback(Ljava/lang/String;)V match the existing Linux contract.

WebBridge::arm now calls the initialization native before vocabulary/subscriptions
and rejects missing exports or JNI exceptions. The fixture checks initialization
order, the class argument, no second initialization after a successful arm, and
failure before subscription when the export is absent. Native startup now logs
"WEB protocol initialized and subscriptions connected" after successful arm.

Validation: 80/80 host tests in build/webbridge-init-host-tests.log; native
client_probe rebuilt; shad run-wdv8ppf3 completed ten seconds with guest_pass=true,
activity_observation_completed=true, presentations advancing, and cleanup complete.
This proves successful startup with the missing lifecycle step, NOT that the
login timeout is fixed. No manual authentication attempt was made after this
change. The next meaningful test is one manual play-web.sh login on this binary.
No cookies were transferred, no verification acknowledgement broadened, and no
human-verification control automated. Standalone Orbis probes lack the Linux MCP
endpoint, so the native runner plus host JNI fixture were used.

## Autonomous isolated-display validation of error handling

run-iccdntad reached the same four challenge lifecycle messages and captcha 403.
The new response capture worked, but recorded json_other with no codes: the real
JSON did not have an errors array. Its raw body was deliberately not retained;
do not infer its fields or failure cause from the empty code list.

The parser now also reads numeric code/errorCode from the root and error object,
and reports types only for a closed set of error/challenge field names. String
values, challenge metadata, tokens and arbitrary error messages stay excluded.
The Firefox status page now displays observed HTTP/error codes with explicit
credential-validity uncertainty. No new acknowledgements or authentication
behavior were introduced.

At the user's request, four autonomous Firefox GUI runs used isolated Xvfb
1280x900 displays (MOZ_ENABLE_WAYLAND=0, WAYLAND_DISPLAY unset). Loopback-only
fixtures supplied array, flat, nested and challenge-shaped no-store POST 403
responses. Each passed exact-byte response preservation, redacted metadata and
the existing bridge return path. These are synthetic API replies, NOT a solved
Roblox challenge or a successful login. No real human-verification button was
automated and no further login attempts were submitted.

Validation: four headed Firefox fixtures; eight Python host cases; JS response
scope/limits/shape/redaction and status tests; web-ext lint zero findings;
80/80 host tests in build/webbridge-response-shapes-tests.log. Native binary
unchanged. The remaining live blocker still needs user-completed verification
and observation of the real response schema; no private response was reconstructed.

## Capture uncached verifier error codes

run-mcdlvccy identifies four real features: challengePageLoaded, challengeParsed,
challengeInitialized, challengeDisplayed. All native calls returned within the
1-ms measurement resolution. The prelude 401 had observed Cookie presence but
no Authorization/CSRF; a later captcha-route 403 had Cookie and CSRF presence.
Header presence does NOT prove their validity or that this is a credential error.
The engine then reported generic challenge failure. No login success.

The actual captcha 403 response body was not found in the remaining diagnostic
Firefox caches; its error code cannot be recovered from the saved status alone.
Do not claim a code or cause for that old response. The extension now observes
only owned-tab XHR/fetch 401/403 responses from apis.roblox.com captcha/challenge
or the exact prelude route, using Firefox StreamFilter. Bytes pass unchanged to
the page, buffering at most 64 KiB with a ten-second disconnect bound. Exported
metadata contains only integer error codes and three allowlisted static message
classifications, never body text or secrets. Capturing does not repeat a request,
solve a challenge, create a token or modify a response.

Validation: eight Python host tests; JS filter tests cover wrong tab/origin/status,
chunk passthrough, redaction, size and time limits; real headless Firefox fixture
POSTs to a loopback-only no-store 403 endpoint and verifies exact response text at
the page plus code-only metadata at the host. Thus a fresh manual attempt is
needed, not another capture that depends on HTTP cache retention. Native binary
unchanged. No timed visible run was opened for this change.

## Cached 401 identified; native dispatch does not block

run-v0noh3_z's four native signal calls all returned in 0 measured milliseconds;
receipt-to-dispatch observations were roughly 55-133 ms (host poll resolution).
This disproves a long blocking signalJavascriptCallback call for that attempt,
not a later engine-processing problem. No authentication success.

Read-only inspection of this diagnostic Firefox profile's HTTP cache identified
https://apis.roblox.com/rotating-client-service/v1/prelude/latest returning HTTP
401, JSON error code 9002 and the static message "Authentication token is missing".
Response Date 2026-10-28 12:15:58 GMT matches the engine's challenge opening at
12:15:57.550Z. Only protocol metadata/error text was extracted; no tokens/cookies
were printed or committed. This identifies the response, NOT whether it is a
fatal cause or an expected optional request while signed out. Do not seed a
personal Firefox cookie or fabricate an authentication token on this evidence.

Next Firefox build records the exact prelude route as a closed route label and
only observed presence booleans for Authorization/Cookie/X-CSRF-Token. No header
values, query strings or request bodies are retained. Request metadata is bounded
and removed on completion/error. Host rejects non-boolean credential metadata.
The old feature allowlist hid unknown protocol identifiers. Feature names now
use the same bounded identifier filter as module/function, exposing the actual
command without navigation data or callback IDs. Acknowledgement policy unchanged.

Validation: seven Python host cases, JS sender/receipt/failure plus header-redaction
checks, real headless Firefox round-trip fixture and web-ext lint (zero findings).
Native binary unchanged from e5fe93f. New manual login is needed to observe these
fields; no timed visible session was launched during this investigation.

## Dispatch timing and usable verifier window

Read-only inspection of run-zfhgsrer's engine log identifies the literal lifecycle
feature challengeDisplayed with data.displayed=true, logged as sent to
WebViewService at the same time as the 61-second generic challenge failure.
This is NOT CaptchaShown, and no new acknowledgement/success is invented for it.
Native delivery counters lack timestamps, so a blocking native call is only a
hypothesis. Do not treat that log timing as proof of the cause.

Native WebBridge now emits private payload-free dispatch-start/return records
with sequence numbers and monotonic call duration. The host retains those and
receipt timestamps, allowing the next manual attempt to distinguish browser
latency, native call blocking, and later engine processing. A host fixture checks
that the start record is visible inside a delayed callback and that its return
duration is measured. The observed challengeDisplayed label is now in metadata's
closed allowlist; forwarded commands and acknowledgement policy are unchanged.

Repeated metrics failures previously displaced other network errors. Status now
aggregates equal host/status/route entries with counts, preserving a distinct 401
through 100 repeats in the regression test. Firefox requests maximization when
opening the verifier because the user's narrow window clipped the button; the
actual compositor layout remains a manual check.

Validation: 80/80 host tests, six Python bridge tests, JS policy tests, real
headless Firefox round trip, rebuilt native client_probe and ten-second shad
startup run-u8dgh3r5 (guest_pass=true, clean bounded observation). No manual
verification/login success claimed. The next step requires the user to log in
and interact with the verifier in a fresh play-web.sh run. Do not automate it.

## Manual callback retry still stalls

run-glg71t_x again reached the verifier at 100%, delivered four Navigation
navigateToFeature commands and received apis.roblox.com HTTP 401. No recognised
lifecycle feature appeared. The engine subsequently reported generic challenge
failure and closed its window; browser-status.json correctly retained that
failure. The callback implementation did NOT resolve this observed login attempt.

The next browser launch records params/nested-params types and recognises known
lifecycle labels even in direct or stringified wrappers, without changing the
forwarded message or broadening acknowledgements. Network failures now carry
only a closed route enum (challenge/rostile/captcha/login/metrics/other), never
paths or queries. Host tests cover direct/nested/stringified metadata and secret
redaction; real Firefox return-path fixture still passes. Need a fresh manual
attempt to learn the actual envelope and failed route, not another guessed reply.

## Firefox verifier callback and failure feedback

Manual run-584f0gv0 reached login after both fields could be entered. The engine
reported /v2/login HTTP 403 with "Challenge is required to authorize the request",
then "Load generic challenge failed" about 61 seconds later. Four Navigation
commands reached the mailbox; apis.roblox.com returned an unidentified 401 and
metrics.roblox.com a transport failure. This does not establish bad credentials.

The Firefox bridge lacked the page callback implemented by Linux Cordial's
webview_captcha.rs. It now acknowledges only page-originated CaptchaShown and
CaptchaSuccess after a correlated native-host receipt confirms mailbox delivery.
Unknown commands receive no answer. IDs cross Firefox compartments as data,
with control-character/1024-byte limits; no scripts or completion events are
fabricated. The engine remains responsible for closing its verifier tab.
This is a verified missing adapter function, not yet a demonstrated fix for the
four commands in the real failed run (their lifecycle features were not captured).

The status page now reports the engine's exact generic-challenge failure via
bounded incremental log reads; only a constant error code leaves the reader.
Closing a window no longer leaves a stale "waiting" status. Credential validity
is explicitly unknown. Tests: 80/80 host tests (build/webbridge-reply-tests.log),
JS sender/receipt/failure checks, callback positive/negative policy checks, and
a real headless Firefox page -> native mailbox -> receipt -> page nativeCallback
-> second mailbox message. All use dummy content, no Roblox authentication.
No new visible timed login run was opened; the next step needs manual login.
Standalone Orbis probes cannot be driven by the Linux Cordial MCP, hence these
private-mailbox/browser fixtures. No native graphics/input code changed.

## IME mouse handoff correction

User run-36cpi28d repeatedly opened and immediately aborted the keyboard when
clicking near (670,312), at the upper part of the username field. The old
adapter forcibly released its mouse press while the IME was active; the engine
then called hideKeyboard and the port aborted the dialog. Holding the physical
click also produced repeated synthetic down edges after those aborts.

Removing that premature release keeps the opening press owned by the editor
until the IME closes. The input adapter then releases it and waits for neutral
buttons before accepting another press. Engine-requested hide/focus changes
still close the dialog and are logged without text or field handles. Simply
waiting for mouse-up before opening did NOT solve this case (run-ch_zv4n7).

The text-dialog fixture now clicks (670,312), uses a long press and requires
that the dialog stays active for at least two seconds and through observation.
Native runs run-0vvr4z7w and run-6645xj2p pass with one open and zero focus-loss
closures; run-ph6cz5e1 also passes the dummy text/password/refocus round trip.
Restoring the premature release fails the strengthened test in run-a2knki7h;
the corrected source and native binary were then restored. The user's real
keyboard retest is pending. The user is busy with work; do NOT
launch another timed visible window until they say they are ready.

## Firefox verifier adapter (latest)

`ports/orbis/play-web.sh` starts a temporary Firefox extension/profile and shad.
The native messagebus classes are registered before JNI_OnLoad; the live
WebView.openWindow/closeWindow subscriptions use the client's own vocabulary.
A private diagnostic mailbox connects to Firefox native messaging. Only the
controlled top-level HTTPS Roblox tab can forward hybrid bridge messages.
Normal daily Firefox profiles are untouched; no cookies/passwords are extracted.

80 host tests pass; real headless Firefox fixture passes repeatedly. Native
run-o2hfd2o4 connects both subscriptions and completes ten seconds. Real user
run-dx1xzqlz opens the bot-verification page and forwards four messages into the
client, but stalls at 100%. At 88.156 seconds the engine reports
ChallengeHybridWebView; at 148.866 seconds it reports Load generic challenge
failed and closes the browser window. Authentication is NOT working yet.
Next build records only command names and failed HTTP status/hostnames for the
next manual login retry. It also preserves Firefox's actual User-Agent and adds
only the Android Hybrid app markers, instead of copying the WebKit base UA.
Whether that identity mismatch caused the verifier stall remains unverified. Do not infer completion from the page's 100% indicator.

See ports/orbis/firefox/README.md for launcher, architecture, tests and limits.
The real PS4 browser adapter remains separate work; shad WebBrowserDialog is
currently stubbed. No CAPTCHA solving or fabricated completion is implemented.

## Text completion correction (latest)

User run `run-z14arjnf` proved host typing/Done, but text did not populate the
field: JNI `String.getBytes(String)` was missing. The old `TEXT committed` log
only proved callback return and was misleading; it now explicitly says field
content is unverified. The later password dialog failed with 0x80bc0030 because
PASSWORD requires BasicLatin (or a numeric type), not Default.

The framework now encodes JNI modified UTF-8 through UTF-16 into standard UTF-8
bytes, preserving NUL and supplementary characters; unsupported encodings and
null charset report Java errors. Password dialogs select BasicLatin.
78 host tests pass; removing getBytes registration fails the JNI framework
fixture, restoring it passes. Two real-client synthetic round trips pass:
`run-averx1uc` and `run-xxshblwo`. Both submit dummy text through the same
completion callback, focus the password field, refocus username, and compare
engine-supplied bytes. Neither automates typing into the host IME nor logs text.
Frame 31 of run-averx1uc visibly contains the dummy username while password is
focused. This proves persistence and rendering AFTER focus changes; focused
field rendering/real Done retest and authentication remain unverified.

## Interactive stability and text input (latest increment)

The visible native-pad run `run-d67hh62m` completed 300 seconds, 18,626 polls
and 587 presentations, with clean teardown/finalizers. The user moved the
pointer and reported no crash, then reported that username/password typing
was unavailable. This is shadPS4 evidence, not physical PS4 or authentication.

The old read-0x91 was a null FramebufferGL passed into DeviceContextGL after
unsupported cube-face/mip framebuffer attachment. Cube FBO views now write
back to their parent texture; the framebuffer table is 256 (previously 16).
RGB10_A2 cube storage/mips preserve 10-bit components. The uniform block limit
now matches the existing 8 KiB backing (512 vec4). Native heap growth caps
speculative allocations at 1 MiB and retries the exact request; real requests
are never reduced. Concurrent diagnostic records avoid racing FILE buffers.

78 host tests pass. Five native graphics regressions pass: renderbuffer
run-k90kcqrb, integer_vertex run-6tz0modv, shader run-g0czo51z, gl run-v27myo4h,
egl run-se0v5cns. Removing cube writeback fails run-ac9wpydd; reverting the
uniform limit fails the large-block host control. Client run-n6cf80g6 also
passes 30 seconds/142 presentations. run-gke45_t3 remains FAILED due to a
corrupted UTF-8 log before the logging fix, despite presenting frames.

Text work follows the observed missing `gameActivity_showKeyboard` and
`NativeTextBoxInfo` constructor, not an assumed Android hardware keyboard.
The class must exist BEFORE JNI_OnLoad, which caches it. Text entry uses an
Orbis IME dialog and the existing Linux sync/finish JNI contracts. NativeHelper receives the instance callback. Dialog opening is verified twice
(run-phzs0i4w, run-wlbly09x); the final runner fails if no dialog opens. Keyboard
typing/accepting into the real client remains for the interactive user test.
Do not claim typing or login yet.
See ports/orbis/INPUT.md. Private captures/client files remain ignored.
The GL trace reaches its 262144-call cap: these are not complete long-run traces.

## Android API diagnostic reaches the welcome screen (previous increment)

Explicit `--client-gl-diagnostic gles3 --client-android-api-diagnostic 26`
now renders Create Account / Sign In, Terms and Privacy at 1280x720.
Runs `run-f6cy59ln` and `run-gwtt3jvd` independently complete the five-second
observation and teardown. Final PPM captures are byte-identical:
`fd5465800407c770efe220ef38ece77ae992719a2ce274287c20b8c701b2552b`.
Inspected local image: `build/android-api26-frame.png` (private, uncommitted).
Control `run-aj938x6l` omits the API override and restores the Android warning.

The two JNI osVersion fields accept API levels, not release strings. The
experiment sets them consistently; production defaults remain empty. Accepted
diagnostic values are 26 and 33, but only 26 was exercised with the real client.
This does not implement or certify Android 8. Host tests cover default and both
profiles, reject invalid strings, and preserve VM isolation. The standalone
Orbis runner is used because the Linux Cordial MCP cannot attach to this probe.

Next: verify real client input/navigation and text entry, network/login, then
world rendering and audio. Existing framework/audio fixtures are not proof of
client input or sound. Long-run stability and physical PS4 remain unverified.

## First visible client frame (previous increment)

The Android client now renders a readable 1280x720 Roblox warning page in
shadPS4. It asks to update Android; both Orbis osVersion fields are currently
empty. Runs `run-zxapb2pz` and `run-vod0v4_y` independently show four presentations
and byte-identical final captures. See [first client frame](ports/orbis/graphics/FIRST_CLIENT_FRAME.md).
The inspected local image is `build/first-roblox-frame.png`.

The diagnostic client must use `GPU.readbacks_mode=2`; prior mode-0 screenshots
were invalid evidence. The runner now sets this for diagnostic captures.
Production GLES versions remain unchanged. This is a visible client UI under
the explicit diagnostic override, not gameplay, a completed Android platform,
or a physical PS4 result. The API-level follow-up is recorded above. The older 0x91 fault can still recur during longer observation.

## Packed colour targets (previous increment)

Native single-level RGB10_A2 2D textures retain real 10/10/10/2 precision through
upload, clear, draw, readback and sampling. DEPTH_COMPONENT32F renderbuffers now
expose the existing native floating-point depth store. The NDK GPU fixture
passes; forcing RGBA8 storage fails exact packed readback. See
[RGB10 targets](ports/orbis/graphics/RGB10_TARGETS.md).

Latest diagnostic client run `run-lylszpam` accepts the 1280x720 RGB10_A2 colour
allocation and DEPTH_COMPONENT32F depth allocation; their framebuffer reports
COMPLETE. No main-colour-buffer initialization error remains in this run.
Shadow RG8, highlight R8 and cube environment targets still fail. No draw calls
or Roblox frame are observed. A later null call follows viewport/scissor setup;
arguments in the preceding run suggest glDrawBuffers, but this is INFERRED.
Next: prove and implement the missing draw-buffer operation, then follow the
remaining attachment/shader errors without advertising GLES3 conformance.
Production versions remain unchanged; no physical PS4 test.

## Cube and volume textures (previous increment)

Cube immutable storage, face/mip subupdates and explicit cube LOD sampling now
have native pixel tests. Real immutable 3D storage/subupdates and sampler3D use
native volume descriptors; voxel, mip, filter, mutation and cleanup tests pass.
The pinned donor compiler is extended only in a private archive copy. Donor
texture-address helper limitations are handled locally in the thin-tile uploader.

Roblox now compiles 370 shaders in the isolated diagnostic run and returns from
AppBridge startup. The previous null call after GL_TEXTURE_3D binding is gone.
Next concrete obstacle: RGB10_A2 storage is rejected, leaving the 1280x720 main
color framebuffer incomplete; depth/shadow configurations also fail. The run
first times out during observation; a longer repeat later faults reading 0x91
from a nonzero code address. The causal relationship to framebuffer failure is
unproven. No Roblox image and no physical PS4 proof. Production capabilities remain unchanged.
See `ports/orbis/graphics/CUBE_VOLUME_TEXTURES.md` and verification.json
`cube_volume_textures` for limits, negative controls and exact evidence.

## Shader storage growth (previous increment)

The 32-object startup barrier is removed: shader metadata now grows lazily to a
bounded 4,096 objects, preserving names, attachments and deferred deletion. Native
tests cover growth, retained compilation, exhaustion, reuse and teardown; a
32-object negative control fails. The diagnostic real-client run now records
244 successful compilations and continues to texture initialization.

Next actual stop: an access violation at code address zero after rejected cube
subimage updates and a rejected GL_TEXTURE_3D binding. A missing 3D texture entry
point is a hypothesis; the exact null indirect call is not yet identified.
Cube textureLod translation also remains incomplete. No Roblox image is verified.
See `ports/orbis/graphics/SHADER_STORAGE.md` and verification.json
`shader_storage_growth`. Production capability strings are unchanged.

## Real-client GL diagnostics (previous increment)

An explicit isolated version override gets past the GLES3 gate without changing
production defaults. Two measured shader translator corrections now let 32 real
Roblox shaders compile in shadPS4: discard validated unused struct declarations,
and accept bounded std140 arrays up to 256 elements (the client needs 192).
The larger block is covered by native pixel readback. No Roblox frame yet.

First remaining shader failure: modern cube `textureLod` does not use the existing
legacy cube-atlas rewrite. Later startup exhausts the 32 live shader slots;
GL_OUT_OF_MEMORY originates at glCreateShader, not its subsequent source call.
Do not hide this with successful stubs or turn the diagnostic override into the
production version. See `ports/orbis/graphics/GL_DIAGNOSTICS.md` and
verification.json `gl_client_diagnostics` for controls, hashes and remaining work.
Captured client sources remain local under ignored build/emulator profiles.

## GPU fence objects (latest increment)

Six GLES sync-object functions now use the verified synchronous GPU completion
path. Native red/green pixel readback verifies fences, ordering and one explicit
presentation; a deliberately false-completion implementation fails. Handle
lifetime, context reset, queries, 128-slot limits and owner failures are covered.
See `ports/orbis/graphics/SYNC_OBJECTS.md` and verification.json `sync_objects`.
This adds bounded synchronous fences, not asynchronous or shared-context support.
GLES3 capability rejection remains; no real Roblox image is established.

## Real-client teardown and clock correction

The actual Android client now completes Activity teardown, all seven registered
finalizers, and guest exit(0) in shadPS4. The missing lifecycle chain is connected;
a separate futex bug compared Android monotonic deadlines with SDK CPU time.
The probe's observation/grace windows now also use actual monotonic time.
See `ports/orbis/runtime/ACTIVITY_TEARDOWN.md` and verification.json
`activity_teardown_and_clock` for negative controls and final runs.
The runner requires teardown/finalizer completion, then cleans up shadPS4's exit
dialog after observing the guest's exit. This is not a physical-console result.
**Still zero Roblox frames:** EGL starts and GLES3 capability rejection remains.
The shutdown limitation described in earlier historical sections is superseded.
One repeat produced malformed log bytes before teardown; its cause is unproven.
The runner now retains diagnostics and rejects malformed logs as success evidence.

## Real-client SQLite startup

Fresh real-client runs exposed two earlier storage defects: missing st_nlink in
the verifier and unsupported POSIX record locks in the Android/native bridge.
Both are corrected separately and tested against old-verifier negative controls.
The real client now initializes rbx-storage.db, with read-only integrity_check
returning ok after cleanup; SQLite/cache-database error lines disappear.
See `ports/orbis/runtime/RECORD_LOCKS.md` and verification.json `sqlite_startup`.
The actual render blocker remains the GLES3 requirement: EGL context creation
succeeds, presentations remain zero, and finalization still requires runner
cleanup. Native allocation and /proc memory information remain missing.
The active verifier is the record-lock build recorded in sqlite_startup; the
older hash below describes the previous graphics milestone only.

## Same-frame continuation

Completed submissions now resume the same acquired image without an implicit
presentation. GPU tests preserve colour/depth/stencil on default and offscreen
targets for Finish/Flush; one explicit swap advances the presentation count once.
See `ports/orbis/graphics/FRAME_CONTINUATION.md` and verification.json
`frame_continuation`. Native swapchain readback and a split-DMA source-buffer
fix in the pinned verifier were required to verify the default image's pixels.
The active verifier hash is now f89beb3ee701a73ed0f99e0fad6bafdbd52f53ff260b1b93b8c8627923ce60b3;
see `ports/orbis/emulator/PARTIAL_IMAGE_DMA.md` for old/new identical-guest evidence.
No real-client frame or physical PS4 verification is claimed.

## Command completion

`glFinish` now submits through the frame owner and waits for completion;
`glFlush` uses the same synchronous path instead of leaving commands buffered.
Raw GPU readback, bypassing the synchronizing readback wrapper, verifies real
completion. Idle/repeat calls, snapshot lifetime and owner-failure controls pass.
See `ports/orbis/graphics/COMMAND_COMPLETION.md` and verification.json
`command_completion`. Same-frame continuation is implemented in the increment above.
No GL sync objects, asynchronous flush or real Roblox rendering is claimed.

## Constant vertex setters and ranged draws

Five missing float constant setters and `glDrawRangeElements` now use the
existing vertex packing/snapshot path. GPU tests cover default components,
context constants across VAOs, all index widths, nonzero starts/offsets,
vertex IDs, invalid inputs, red negative controls and snapshot isolation.
See `ports/orbis/graphics/VERTEX_RANGES.md` and verification.json
`vertex_constants_ranges`. Triangle lists/strips and element-buffer input only;
other primitive modes and client-memory indices remain unsupported.
The real-client capability gate remains unresolved; no Roblox frame is verified.

## NPOT 2D mip generation

Automatic mip generation now accepts non-power-of-two 2D dimensions. GPU
readbacks verify odd-edge inclusion, both axes, byte channel defaults, mutable
and immutable chains, and old/new snapshots across regeneration. The old guard
fails the expanded fixture; the new path passes. See `ports/orbis/graphics/MIPMAPS.md`
and verification.json `npot_mip_generation`. Cubes retain the POT restriction.
No new exported names or capability claims; Roblox still has no verified frame.

## Immutable 2D texture storage

`glTexStorage2D` allocates fixed R8/RG8/RGB8/RGBA8 dimensions and mip levels.
Byte uploads to individual levels now reach native GPU sampling, including NPOT
sizes and short mip chains. Tests verify exact channel values, LOD clamping,
redefinition guards, accounting, update/delete snapshot isolation and bounded
mipmap generation. See `ports/orbis/graphics/TEXTURE_STORAGE.md` and
verification.json `texture_storage`. Four more names are exported, not four
unrestricted GLES implementations. Real-client GLES3 refusal remains unresolved.

## Buffer mapping

Read/write range mapping, unmapping, relative explicit flushes and map queries
now work on the supported CPU-backed buffer targets. Draw/copy/subdata guards
reject mapped stores. GPU tests cover snapshot isolation, partial flushes,
reinitialization and deletion of mapped buffers retained by inactive VAOs.
See `ports/orbis/graphics/BUFFER_MAPPING.md` and verification.json `buffer_mapping`.
Pixel pack/unpack, transform feedback and additional texture formats remain
GLES gaps. No real Roblox image or GLES3 conformance is claimed.

## Buffer copies

Copy-read/write bindings and `glCopyBufferSubData` now handle bounded copies into
vertex, index and uniform stores, including checked disjoint self-copies.
GPU checks verify copied data, later mutations, deletion and snapshot isolation;
range/alias errors preserve destination canaries. All nine buffer usage hints and
64-bit size/usage queries are supported. See `ports/orbis/graphics/BUFFER_COPIES.md`
and verification.json `buffer_copies`. Mapping was added in the increment above;
additional buffer targets remain unsupported. The real Roblox GLES3 gate is still unresolved.

## Integer absolute-value lowering

The former yellow-instead-of-green varying control now passes with the same
guest binary after changing the verifier's IAbs32 backend to arithmetic shift,
XOR and subtraction. Explicit abs tests add zero/sign/large-value GPU checks.
See `ports/orbis/emulator/INTEGER_ABS.md` and verification.json
`integer_abs_lowering` for evidence, patch and exact builds. The old executable is
retained at `build/emulator-fd-build/shadps4-before-abs-lowering`.
Both normal and `--integer-uniform-varying-control` probes must now pass on the
patched verifier. The old verifier still fails the original control.

Default-block integer uniforms remain covered in `INTEGER_UNIFORMS.md`. The
underlying host/compiler cause of the SAbs pattern failure is not fully established.
Next GLES work remains additional texture formats/targets, buffer targets and other
missing semantics; there is still no Roblox frame or GLES3 conformance claim.

## Sampler objects

Bounded 2D sampler objects now override filtering/wrapping independently per
texture unit. GPU readbacks verify two units sharing one texture, swapped bindings,
changes, deletion before readback, fallback to texture settings and linear filtering.
Feedback and incomplete mip sampling remain errors. See
`ports/orbis/graphics/SAMPLER_OBJECTS.md` for limits and verification.json
`sampler_objects` for exact runs. The real Roblox GLES3 gate remains unresolved.

## Uniform reflection

Uniform indices, active-uniform queries and member offset/type/stride reflection
are now exported. Public indices exclude compiler helpers and match block member
lists; default-block offsets/strides report -1. The mixed UBO probe packs data
from queried layout, checks against independent offsets, then verifies GPU pixels.
See `ports/orbis/graphics/UNIFORM_REFLECTION.md` and verification.json
`uniform_reflection` for evidence and limits.

Current name inventory is 180 mapped / 66 missing out of 246 GLES3 entries, not
conformance. Still no Roblox frame; additional shader/texture semantics remain.

## Scalar/vector uniform types and emulator compare fix (previous increment)

Uniform blocks now accept float/int/uint scalars, vec2/3/4, ivec2/3/4,
uvec2/3/4, precision qualifiers and fixed arrays alongside mat4. A mixed 192-byte
block verifies vec3/scalar packing, array strides and exact integer bits. Baseline,
32 single-bit corruptions and restored data are checked by GPU readback.

A real shadPS4 bug was exposed: unsigned SOPK comparisons sign-extended their
16-bit immediate. The same guest binary fails on the old emulator and passes
with zero extension restored. Source patch is under `ports/orbis/emulator/`;
old binary is retained as `build/emulator-fd-build/shadps4-before-unsigned-sopk`.
The updated test binary is still `build/emulator-fd-build/shadps4`; use the hash
recorded in verification.json `uniform_scalar_vector_types`. Fix also pushed to
NichlasEk/shadPS4, branch `fix/unsigned-sopk-immediate`, commit `f46f75a6`.

Still no Roblox frame or full GLES3. Full member reflection, more shader and
texture forms remain. See `ports/orbis/graphics/UNIFORM_BLOCKS.md`.

## Bounded std140 uniform blocks (previous increment)

ES300 named blocks with vec4/mat4 and fixed arrays now reach native GPU uniform
buffers. Shared-stage reflection, block queries, indexed base/range binding,
deferred draw snapshots and deletion handling are implemented. Pixel checks
verify nonzero offsets and source mutation after a draw; wrong-offset mutation
fails. See `ports/orbis/graphics/UNIFORM_BLOCKS.md` and verification.json
`uniform_buffer_blocks` for evidence and limitations.

Name inventory: 137 mapped / 109 missing of 246 GLES3 entries, not conformance.
Still no Roblox image. Shared/packed layouts, other block types, full reflection,
textures and other GLES3 semantics remain; advertised versions are unchanged.

## Vertex array objects (previous increment)

Native VAO creation/binding/deletion now captures vertex formats, buffer objects,
strides/offsets, enables, divisors and the element buffer. Current generic values
and ARRAY_BUFFER remain global. Inactive VAOs retain deleted buffers by object
identity even when numeric names are reused. Native readbacks verify switching,
deferred lifetime and constants. See `ports/orbis/graphics/VERTEX_ARRAYS.md` and
verification.json `vertex_array_objects` for exact evidence and limits.

Name inventory is now 129 mapped / 117 missing of 246 GLES3 core entries; this
is not conformance. **Still no Roblox frame**, full GLES3 or physical-console
result. Remaining work includes uniform blocks, textures and vertex queries.

## Bounded ES300 shader translation (previous increment)

GLSL ES 3.00 integer vertex inputs, explicit attribute locations, float varyings,
one vec4 fragment output and vertex/instance IDs now pass through the ordinary
GL shader-source compile/link path. Native integer/instancing GPU readbacks pass;
this replaces the previous fixture's direct Vulkan-GLSL import. Explicit shader
locations take precedence over API bindings. Unsupported interface forms fail
with diagnostics. See `ports/orbis/graphics/ES300_TRANSLATION.md` and
verification.json `es300_shader_translation` for evidence and limits.

**Still no Roblox image or full GLES3 support.** Version strings remain honest
and unchanged. Uniform blocks, textures and other GLES semantics remain.

## Sonic vertex/instancing reuse integrated (previous increment)

Eight additional GL entries now provide integer attributes/constants, attribute
divisors and instanced array/indexed drawing. Sonic's shader-semantic/binding
mapping and GFX7 instance-step setup were adapted into a **private** Robdux
Vulkan archive; no sibling checkout or library was edited. Signed/unsigned
packing, SPIR-V input reflection, per-instance snapshots and pipeline keys are
new PS4GL implementation. Source/patch/archive hashes and license are recorded.

The new native `integer_vertex_probe` checks six storage formats and exact
integer extremes, constants, range/canary protection, four instance positions
and IDs, divisors, 8/16/32-bit indices with offsets, zero/negative counts and
GPU colors. A divisor-ignore mutation fails; restored production passes.
Existing GL/EGL/renderbuffer GPU probes pass. Exact evidence is in
verification.json `integer_vertex_instancing_reuse`.

**Still no Roblox image.** GL version remains experimental. The original GPU fixture
used explicit Vulkan GLSL; the latest increment above connects a bounded ES300
source path. Remaining work includes modern interfaces, VAOs, uniform blocks,
texture storage/arrays and remaining GLES semantics. There are now 125 matching names
and 121 missing names out of 246 GLES3 core entries; this is not conformance.
Read `ports/orbis/graphics/INTEGER_INSTANCING.md` before extending the renderer.

## Engine starts; verified blocker is GLES 3 capability (previous increment)

The real client now passes post-settings initialization, nativeGameGlobalInit,
nativeUpdateAdapterInit, V2InitWithParams, StartLuaAppDM, scheduler foreground
and V2StartAppWithParams. It creates an EGL context and 1280x720 surface on the
engine thread, then refuses the renderer: **OpenGL ES 3.0 support or higher
required on mobile hardware.** Presentations remain zero. No Roblox image,
playable app, physical PS4 test or installation package is established.

This increment implements:
- Linux futex WAIT/WAKE/BITSET address queues with exact wake counts/deadlines.
  A native 20ms deadline test exposed an SDK libc++ ETIMEDOUT mismatch; native
  POSIX waits fix it. See `ports/orbis/runtime/FUTEX.md` for limits.
- Full six-step bootstrap order, typed empty process-exit history, real storage
  JNI exports, private `/data/cordial-activity` guest cwd and the APK CA bundle.
- Linux getrandom syscall 318 via the existing system entropy source. This
  removed the abort during nativeGameGlobalInit; no synthetic random bytes.
- Explicit initial EGL ownership release/claim. A different render thread
  works; contenders are still refused. Not general context migration.
- Game-loaded and orientation notifications recorded in helper snapshots.
  Receiving these notifications is not image/gameplay proof.
- Stream lifetime retained for workers during finalization, plus structured
  runner fields separating startup, graphics capability and actual image proof.

76 host tests pass. Native futex `run-a2cz9486`, entropy `run-n_fx6mrg`, Activity
`run-1g2peu2q`, process control `run-_b2ig9fe` and EGL/GPU transfer
`run-de3l47qn` all pass with verified cleanup. A wrong wake-count negative
control fails; production source was restored. Final real-client evidence is
recorded in verification.json under `engine_bootstrap_and_gles3_gate`.

The real-client bounded observation completes, with APP_READY Landing and one
onGameLoaded notification, but zero presents and one onFlagsFailed notification.
The overall runner remains FAIL: guest process finalization does not complete
before its deadline, so the runner forcibly cleans up its own process group.
Parent-launched GDB showed the main thread inside guest finalizers. Do not
reinterpret that runner failure as image success or graceful shutdown.

Next work is renderer capability, **not another missing bootstrap import**.
`ports/orbis/graphics/GLES3_GATE.md` and reproducible `gles3-gap.json` record 129
missing core names out of 246; matching names are not semantic conformance.
Implement/verify the required shader, buffer, texture, framebuffer and sync
behavior before advertising GLES3. Do not raise version strings or Android API
level to suppress the engine check. Keep the existing successful native GPU
fixture as a regression gate. Remaining independent issues include flag-failure
notification, native shutdown and network/procfs limitations.

Reproduce with the direct-memory command in the following historical section (30 seconds
suffices to observe startup and refusal). MCP cannot attach before native
app/control startup, so native probes and parent debugger launches were used.
No host ptrace policy changed; no client binary disassembly was needed.

## Direct-backed guest mappings connected; bridge now waits (previous increment)

With explicit `--client-direct-memory`, guest anonymous, non-fixed, non-executable
mappings >=256 MiB now use real direct backing, explicit zero-fill and requested
final protections. The rest use the existing native path. `direct_backing.h`
tracks virtual/physical intervals under the provider lock. Plans allocate their
metadata before kernel mutation; unmap and fixed replacement split/release the
backing. Physical-release failure after virtual mutation aborts instead of
reporting success or allowing an unsafe retry. mremap's discard now uses owned
unmap, including cleanup if source-unmap bookkeeping allocation throws.

Native probe `run-_49bkwj5` passes full zero readback, prefix/suffix trimming,
middle MAP_FIXED replacement, mixed flexible/direct unmap, R/RW transitions,
shrink and forced moving remap, neighbour preservation, zero tail and final
zero tracked backing. 75 host tests pass. The physical-offset negative control
fails the independent ownership test; original source was restored and all
75 tests rerun. Native production targets were rebuilt and the probe rerun.

**Real client:** `run-xut9ny5y` (30 seconds) and `run-_2htsgw7` (90 seconds)
both successfully map 1,073,807,360 bytes through the new direct path. Logs have
zero flexible-memory refusals, zero RBXCRASH panics and zero null-read faults.
Both enter V2InitWithParams but do not return before the deadline. The runner
therefore reports FAIL and cleans up; absence of a crash is not completed
startup. Lua/start/presentation observation remains unreached. Worker names
include asset-cache/BatchAssetApi; logs alone do not locate the wait.

Reproduce:
`python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe client_probe --client-library build/roblox-input/libroblox.so --client-jni-onload --client-activity --client-apk build/roblox-input/candidate-0.apk --client-settings build/roblox-input/client-settings.json --client-direct-memory --timeout-seconds 90`

Next locate the bridge wait with a debugger launched as the emulator's parent,
or discriminating provider traces. An attempted attach to this run was denied
by host ptrace policy; no system settings were changed. Do not assume network,
filesystem or a mutex is responsible from worker names alone. Keep the direct
backend explicit until more client paths and hardware are tested. The runner
now accepts bounded per-probe deadlines from 1 to 120 seconds (default 30).
MCP cannot attach before app/control startup; native diagnostics remain required.
No physical PS4 or rendered-client-frame proof exists.

## Direct-memory feasibility verified (previous increment)

New native-only `direct_memory_probe` tests the exact 0x40010000-byte request
seen in the client. In shadPS4 `run-nmjq61jp` allocates/maps that size from the
reported 4,831,838,208-byte direct pool, explicitly zeros and reads back the
entire allocation, and verifies two distinct markers in every 16 KiB page.
It changes one page R -> RW, checks data, unmaps/releases prefix and suffix,
checks the live middle, then frees everything and reallocates the original
exact physical interval. All pass. R protection acceptance is tested; a write
fault on an R-only page is not tested. This is emulator evidence, not PS4 proof.

Negative control `run-jqvd08ej` omits trailing page-marker writes and fails the
readback check; original source is restored and the final positive run passes.
The probe is explicit-only, not added to the default runner batch. Reproduce:
`python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe direct_memory_probe`

**Client mmap is unchanged.** The result establishes a backing pool that can
handle the large request, not a complete Android memory provider or a fix for
RSL panic. The previously verified 74-host-test baseline has not been rerun for
this native-only standalone addition; native build, positive/negative control,
runner syntax and cleanup are verified. See verification.json for hashes.
MCP cannot drive this native memory probe or the client before app/control startup.

Next implement direct-backed mapping ownership before enabling it in the client:
- Keep virtual intervals paired with physical offsets; preserve zero-fill and
  requested permissions. Direct allocations must be explicitly initialized.
- Split/release backing on prefix, suffix and middle munmap; validate replacement
  by MAP_FIXED, mixed flexible/direct ranges, and allocation/release errors.
- Audit mremap cleanup: its current discard lambda calls ::munmap directly, which
  would leak direct backing if used unchanged after a direct-backed allocation.
- Avoid forwarding NORESERVE to a NoAccess-only reservation; requested RW access
  must actually work. Never shrink the requested interval or invent success.
- Re-run the real client only after backing lifecycle/error tests pass. Whether
  memory refusal causes RSL panic is still an open question.

## Correct bridge initialization order; repeated RSL panic (previous increment)

The previous revision skipped `nativeAppBridgeV2InitWithParams`: setting
MainGameActivity's InitParams is not equivalent to initializing the engine's
bridge. `prepare_app` now preflights all three exports and orders bridge init,
StartLuaAppDM and scheduler foreground (`false`, `ASMA.start`) before StartApp.
This follows upstream load.rs and docs/traces/render-bringup-sequence.log.
Unknown APIs are not stubbed. Exceptions/finish stop the sequence immediately;
partly executed preparation cannot be replayed or advance to StartApp.

Actual runs `run-301lv9fq` and `run-p5yqufjn` enter V2InitWithParams after settings
and lifecycle, then emit `RBXCRASH: FatalRuntimeError (RSL - panic:
7179168-Kernel,2090)` before returning. Lua, foreground and StartApp are therefore
not reached. The prior null read is not the current stopping point. Both bounded
runs fail and clean up. No frame or gameplay is verified.

The second run enables large-mapping diagnostics without changing allocation
semantics or errno. It confirms the repeated 1 GiB + 64 KiB requests reach
our Android raw_mmap with protection=3 and flags=0x4022 (PRIVATE|ANONYMOUS|
NORESERVE). They are not purely internal SDK allocator calls. Our Orbis branch
maps ordinary anonymous memory and shadPS4 rejects it against the flexible pool.
The emulator's Void reservation path is NoAccess, so blindly substituting it
for a read/write mapping would be wrong. Map requests still fail honestly.
The causal relationship between these refusals and RSL panic remains unknown.
Next investigate real reservation/commit/trim needs and remaining startup
prerequisites; do not shrink mappings, fake success, or disable engine checks.

74 host tests pass including all three preparation-stage exception paths,
exact order/context, duplicate rejection and prevention of StartApp before
preparation completes. Native fixture and current artifact hashes are recorded
in verification.json. MCP cannot attach before app/control startup, so bounded
fixtures and real-client diagnostics remain necessary. No client disassembly.

## InitParams/AppBridge wired; real client enters AppBridge then faults (previous increment)

The parameter bridge is implemented in `runtime/app_params.cpp`. InitParams
uses `/app0/assets/content`, actual diagnostic window dimensions, and the same
Cordial PS4 identity as the existing device properties. Unknown OS/client/memory/
physical-size fields remain empty/zero. Density 1 is diagnostic policy. No VR,
account, keyboard/mouse/touch capability or measured display size is claimed.
StartAppParams uses the existing owned `android/view/Surface` type, not a second
placeholder. Its signed-out identity is user 0 with empty username.

ActivityBoundary now calls nativeAppBridgeSetInitParams after asset setup and
before lifecycle, then nativeAppBridgeV2StartAppWithParams after lifecycle.
It validates the content directory and stage, rejects duplicate calls, preserves
pending JNI exceptions and makes partial native failures terminal. Local JNI
frames bound temporary references even when a native callback throws.

**Actual client:** final run `run-bmzg4vl6` returns from InitParams, settings,
flag registration and all lifecycle callbacks, then **enters AppBridge start**.
It does not return: shadPS4 reports a read from address 0x0 at code address
0x202b4a2ea. The emulator also rejects repeated 0x40010000-byte mappings
(1 GiB + 64 KiB) with `Out of flexible memory`. Their causal relationship to
the null read is not established. The bounded diagnostic fails and cleans up;
no presentation observation is reached and no frame is proven.
Earlier run `run-d387rukd` stopped during settings after InitParams with the
same large mapping refusals, so the exact stopping stage is not deterministic.

74 host tests pass (`build/appbridge-final-host-test.log`), including real
Surface peer identity through the StartAppParams accessor, resource path,
call ordering, duplicate refusal, and injected InitParams/AppBridge exceptions.
Native fixture `run-0t63ft23` passes with controlled callbacks, not Roblox.
See verification.json for the repeat client run, artifacts and cleanup result.

Next investigate the large anonymous allocation path: runtime/mapping.cpp uses
native mmap for Orbis anonymous memory, which consumes flexible memory. Determine
whether the failing request originates there or inside another native allocator
before implementing a direct-memory or reservation strategy. Preserve munmap,
mprotect and mremap semantics; do not shrink the requested mapping or fake
allocation success. Also compare the missing startup prerequisites with upstream and classify the
AppBridge null read before attributing it to memory. Preserve the separate
presentation observation after a successful return. Upstream startup
also includes Lua DataModel and scheduler-foreground steps not yet ported here.
MCP still cannot attach before the app/control surface exists; bounded diagnostics
are necessary. No client binary disassembly was used.

## Engine asset setup and extracted content (previous increment)

`run-ys8k6yv_` now calls the real
`Java_com_roblox_client_JNIAAssetManagerSetup_initNative` before lifecycle
startup, with the class (static JNI call) and the same owned AssetManager used
by Activity/Resources. It returns without a pending exception; all prior startup
gates and five-second observation still pass, with zero EGL presentations.
This proves native setup returned, not that engine asset reads have occurred.

The runner extracts the private APK's assets into each fresh run's
`/app0/assets`, with content at `/app0/assets/content`. All 596 files,
87,090,374 bytes, were independently read back and SHA256-checked against the
local assets.manifest. The archive and extracted files remain ignored/local.
`stage_assets.py` rejects traversal, backslashes, symlinks/special files,
duplicates, oversized archives, missing content and reused target directories;
partial extraction is removed on failure. Its adversarial/roundtrip test is
registered with CTest. 74 host tests pass; `run-gkb5zqq6` passes the native
Activity fixture, including asset-peer identity, once-only and exception cases.

InitParams and AppBridge themselves are still unported. The next step is the
owned parameter objects and nativeAppBridgeSetInitParams, passing the extracted
content directory rather than the APK path. Then implement StartAppParams with
the existing real Surface. Existing command below now stages resources
implicitly when --client-activity is requested. MCP still cannot attach at this
pre-app startup stage; the bounded native diagnostic remains necessary.

## Activity initialization, settings and Surface delivery (earlier increment)

**Real client run `run-cvn3wfhe` returns a nonzero Activity handle, attaches
InputConnection, accepts the official settings snapshot (code 0), registers
139 traced native flags, and returns from all six lifecycle/Surface callbacks.**
JNI_OnLoad returns JNI 1.6 without a pending exception. The main looper then
runs for five seconds: 23 polls, EGL presentations 0 -> 0. This is startup
plumbing, **not a Roblox frame, login, gameplay or physical-console proof**.
The runner waits for the observation-completion marker, not the earlier lifecycle
marker; cleanup completed without forced killing. Native EGL presentation counts
use atomic loads/increments so observation does not race with a renderer.

This increment cleared the observed editor metadata, Configuration.locale,
WindowInsetsCompat.Type, MotionEvent/KeyEvent, missing main ALooper, text State/
InputConnection, Resources/DisplayMetrics and NativeHelper requirements.
Locale and resources preserve Configuration/Assets identity. Editor metadata,
text/selection/composition and keyboard requests are retained under a mutex;
there is no physical keyboard UI or controller delivery yet. Invalid pointer
indices and unavailable event history throw instead of inventing coordinates.
Display density 1 / 160 dpi is a diagnostic policy, not a physical measurement.
NativeHelper records notifications and byte lengths; no flag payload persistence
is implemented. Unknown Java APIs remain absent.

`ClientBootstrap` delivers explicitly staged official settings and native flag
names to actual client exports. It serializes concurrent callers, preserves
caller exceptions, attaches/detaches only threads it owns, and never retries
partly executed native work after failure. This completes settings/flags only,
not the entire application bootstrap. Missing settings still explicitly fails.
The optional file is downloaded from the existing Cordial default endpoint:
`https://clientsettingscdn.roblox.com/v2/settings/application/AndroidApp`.
Local snapshot: 1,419,874 bytes, 23,747 applicationSettings entries, SHA256
`a499d8eebeb87763c1931170988572b038e923ff7679ecc1997a336347875628`.
Private APK/ELF/settings remain ignored; only their hashes are recorded.

73/73 host tests pass (`build/activity-final-host-test.log`). Negative controls
removing settings rejection and discarding editor metadata fail at bootstrap
fixture line 45 and Activity fixture line 103 respectively; production sources
were restored and the full suite rerun. Native fixtures and artifact hashes are
recorded in `ports/orbis/verification.json`. MCP cannot attach before the native
app/control surface exists; bounded fixtures and real-client probes cover this
stage. No client disassembly was used.

Next implement the separate engine app startup in small verified stages:
- Follow `native/init_params.cpp` and the call order in
  `crates/cordial-runtime/src/bin/load.rs` (setInitParams near 3660, startApp near
  4650), checking `docs/traces/` before any binary investigation.
- APK content staging is now implemented above. PlatformParams.assetFolderPath
  must be `/app0/assets/content`, not the APK filename.
- Implement InitParams/PlatformParams using owned peers (asset setup now returns);
  then StartAppParams/nativeAppBridgeV2StartAppWithParams with the real Surface.
  Do not copy upstream's empty AppSurface or report success for missing services.
- Keep lifecycle/observation success separate from presentations and actual frame
  content. Current five-second zero count alone does not diagnose a renderer bug.
Native AGDK teardown is still unimplemented; objects live until probe exit.

Reproduce (private inputs stay local):
`python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe client_probe --client-library build/roblox-input/libroblox.so --client-jni-onload --client-activity --client-apk build/roblox-input/candidate-0.apk --client-settings build/roblox-input/client-settings.json`

## WebRTC JNI output and completed JNI_OnLoad (previous increment)

**The real client now returns from JNI_OnLoad with JNI 1.6 and no pending Java
exception in shadPS4.** Final run `run-2b879cmo` repeats the result first seen in
`run-l5mf61x3`. This is JNI initialization, not Activity, a rendered frame,
login, gameplay, or client-produced audio. The prior missing-manager assertion
is passed. Other unregistered framework classes remain in the lookup log.

`runtime/webrtc_audio.cpp` registers the Track JNI constructor, buffer setup,
start/stop/release and frame-count methods against the real Orbis PCM backend.
It checks engine-registered native callback descriptors before calling them,
retains the direct buffer, attaches the worker to the owned VM, pulls 10-ms
frames, and closes the output on errors/stop. Worker state has separate lifetime
from the Java wrapper; external stop joins before reusing resources. Start/stop
from within the callback are rejected/stopped without self-joining. The VM must
outlive these objects. A stalled synchronous backend can still delay join.
Only 48 kHz mono/stereo and buffer factor 1 are accepted. Reinitializing an
already-cached buffer is rejected; stop/start may reuse that buffer.

Manager and Record explicitly report unavailable full-duplex/capture init;
they open no device and fabricate no captured samples. Remaining Android audio
methods are absent rather than successful no-ops. The real client's successful
JNI_OnLoad does not prove it invoked Track playback or a voice session.

71/71 host tests pass. `run-fz54h052` passes JNI callback/signature/PCM/worker
and failure fixtures in shadPS4, then the same JNI path with the real Orbis
output API and silence. Fixtures cover missing and wrong-signature callbacks,
invalid format/factor, retained buffer addresses, backend open/write failures,
callback exceptions, stop/restart and unavailable capture. Removing the actual
playout callback makes the host fixture fail at line 68; source was restored,
rebuilt and retested. No audible-output or physical-PS4 claim.

Next: adapt native/game_activity.cpp lifecycle and native/init_params.cpp launch
state, with the existing native window/EGL adapters. Activity creation and
surface delivery need their own explicit diagnostic gate; successful JNI_OnLoad
must not be labeled full client startup. Keep the strict missing-class behavior.
MCP still has no native framework/control socket; bounded probes remain required.

## Orbis PCM output foundation (previous increment)

`runtime/audio_output.*` now implements a synchronous, single-owner S16 PCM
stream for 48 kHz mono/stereo. WebRTC-sized 480-frame writes are repacked into
256-frame Orbis blocks without dropping/reordering samples. Explicit drain pads
only the final tail; close discards an undrained tail. Output errors poison the
stream until close/reopen, and close failure retains ownership for retry.
`audio_output_orbis.cpp` uses real sceAudioOutInit/Open/Output/Close. Each block
is followed by Output(handle, nullptr) to wait before buffer reuse or closure.
Already-initialized audio is accepted; other native errors are propagated.
No microphone is opened and no unavailable capture capability is advertised.

70/70 host tests pass. `run-36l5bec3` passes the same deterministic PCM/error
fixture in shadPS4 and real native mono/stereo open/write/drain/close/reopen with
silence. A host negative control replacing input samples with zero fails at
fixture line 38. The production implementation was restored and retested.
This proves the API boundary and PCM reblocking, **not audible output, physical
PS4 audio or a working WebRTC session**. The fixture's exact PCM checks use an
injected sink; the native backend run uses silence and checks returned statuses.

**The client JNI blocker is unchanged:** WebRtcAudioManager is not registered.
Next connect this backend to the upstream WebRtcAudioTrack's engine-registered
nativeCacheDirectBufferAddress/nativeGetPlayoutData callbacks, with owned buffers
and stop/join ordering. Manager and Record must report unavailable capture
honestly; do not report full audio initialization merely because output works.
Test missing callbacks, backend failure, shutdown and buffer lifetime before
rerunning the real JNI client. No real-client rerun was needed for this isolated,
not-yet-linked backend; the prior failed JNI report remains current.

Command:
`python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe audio_output_probe`

## Strict bootstrap class loader and device data (previous increment)

The real client's JNI_OnLoad now passes the NativeGLJavaInterface/class-loader
assertion. `runtime/framework.cpp` registers a per-VM ClassLoader with real
loadClass/findClass lookup and Class.getClassLoader; unknown names throw
ClassNotFoundException without inserting classes, and null names throw
NullPointerException. NativeGLJavaInterface.getDeviceStaticParams returns the
native property provider's model/manufacturer/device and 64-bit architecture.
Unknown OS/app/SoC versions remain empty. No Android API level is invented.

**JNI_OnLoad still does not return.** Run `run-9tpq23ak` reaches WebRTC's
helpers_android.cc:75 assertion for missing
`org/webrtc/voiceengine/WebRtcAudioManager`. Several other framework classes
are also absent; the ledger records the observed list. Class registration is
partial and does not establish Activity, rendering, login, audio or gameplay.

All 69 host tests pass. The standalone JNI probe also passes in shadPS4,
including class identity, exception types, device fields, duplicate-registration
rejection and VM isolation. A host negative control that creates unknown classes
instead of rejecting them fails at fixture line 15; the production source was
restored and rebuilt. Native client load-only and JNI failure remain separate.

Next: port the WebRTC audio bridge from native/audio_classes.cpp against a real
Orbis audio backend. Its Linux manager/record/track implementations depend on
PipeWire streams and engine-registered native callbacks. Do not copy its 48-kHz
capability claims or successful init into Orbis without implementing and testing
the callback/buffer/device path. Manager, Record and Track must be reviewed
together; test unavailable-device errors and resource cleanup as well as output.
MCP still cannot attach before native framework startup; these are bounded
standalone and real-client probes. No proprietary input is committed.

## All static imports resolved; constructors return (previous increment)

**Zero strong imports remain unregistered** (700 provider symbols, 568 strong
imports in the private client). Binary128 powl uses the original Bionic/FreeBSD
algorithm with isolated SoftFloat helpers; 512 independent power references
show max 1 ULP in shadPS4 (fixture bound 4 ULP). A return-base control fails.
Numbers probes retain the prior parser/fused-math tests and controls.
The old mutex test rejected powl by name; it now retains the unsupported-native
forwarding guard using sqrtl, which is still not exported.

Client dlopen initially hung while enumerating CPU frequency paths beyond CPU
550000. A diagnostic confirms sysconf selector 0x60. Android CPU selectors now
map to native sysconf selectors, with explicit zero/failure errors and errno
isolation. Independent NDK selector/error controls pass. The SDK reports 1/1
in shadPS4; its cpuset_getaffinity backend is an emulator stub, so these are
conservative SDK fallback counts, not verified physical/emulated CPU topology.
No fake procfs frequency data or hardcoded adapter CPU count was added.

**Actual client relocation and constructors now return.** The ordinary
client_probe checks that JNI_OnLoad exists but does not invoke it. The explicit
--client-jni-onload mode creates libjnivm with ReturnNull=true. Direct invocation
first exposed a lost VM reserved owner on real worker threads. The existing
upstream owner-preserving invocation pattern and a cleared-owner self-check
now advance to real FindClass calls. The client clears the public invocation
table's reserved owner; private delegation retains the real VM identity.

**At this previous increment, JNI_OnLoad had not returned successfully.** The client
reported a HardAssert because com/roblox/engine/jni/NativeGLJavaInterface is absent
and cannot supply a Java class loader. Several locale/user/logging/audio/video
classes are also requested and missing. No empty success classes are fabricated.
See runtime/CLIENT_BOOTSTRAP.md, third_party/bionic/powl/README.md and the current
verification ledger for exact evidence and limits. All 69 host tests pass;
load-only native PASS and JNI native FAIL are deliberately separate gates.

Next port the actual class-loader and Android framework implementations from
native/android_classes.cpp, native/init_params.cpp and native/game_activity.cpp,
reusing existing Orbis graphics/window/media adapters where applicable. Audit
the Java invocation callbacks as a reusable component rather than equating this
diagnostic with complete JNI support. Memory logs still show failed 1 GiB flexible
mappings followed by smaller allocations; CPU affinity emulation and physical
PS4 remain unverified. No window, login, frame, audio or gameplay is established.

Commands (private client stays ignored):

```sh
python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe client_probe --client-library build/roblox-input/libroblox.so
python3 ports/orbis/run-emulator.py --emulator build/emulator-fd-build/shadps4 --probe client_probe --client-library build/roblox-input/libroblox.so --client-jni-onload
```

## Binary128 fused multiply-add (previous increment)

fmal now uses Berkeley SoftFloat 3e's real binary128 fused operation. NDK tests
pass in shadPS4, including fused cancellation, signed zeros, invalid input,
512 independent GNU libquadmath result/flag vectors, MXCSR preservation and
four workers with different rounding modes. Returning the addend is rejected.
All 69 host tests pass; reports are in verification.json under binary128_fma.
Source provenance and limits are in third_party/softfloat/README.md.

The client records **699 registered symbols** and now stops at **powl**, the
only strong import still absent. No constructors/JNI_OnLoad or gameplay have
run. SSE flags are verified; x87 is untouched and hardware traps are unverified.
Next adapt the Bionic/FreeBSD binary128 powl algorithm with real binary128
arithmetic, never native extended80 or narrowed double. The reference source is
ignored build/reference-e_powl.c. It needs floorl, sqrtl, scalbnl and compiler
binary128 arithmetic/conversion helpers; source compilation alone is not proof.

## Binary128 parsing (previous increment)

strtold_l now uses Bionic/OpenBSD gdtoa to produce binary128 bits directly.
NDK fixtures pass in shadPS4: low mantissa precision, subnormals, four rounding
modes, 320 GNU libquadmath reference vectors, range/end-pointer/errno behaviour,
four workers and injected initial-bigint allocation failure. A cleared-mantissa
control fails. All 69 host tests pass. Reports are under binary128_parsing in
verification.json; source/limits are in third_party/bionic/gdtoa/README.md.

A native failure exposed SDK fegetround/__fesetround no-ops. The adapter now
manages SSE MXCSR directly, restores controls/flags and preserves x87. Hardware
floating-point traps and later allocation failures are not comprehensively tested.
The actual client records 698 registered symbols and stops at **fmal**. Only
**fmal and powl** remain absent among strong imports. Constructors/JNI_OnLoad,
startup, gameplay and physical PS4 execution remain unverified.

Next: real binary128 fused arithmetic. Berkeley SoftFloat 3e is downloaded and
being evaluated under ignored build/softfloat-reference; no arithmetic export has
been registered. Its archive SHA-256 is
21130ce885d35c1fe73fc1e1bf2244178167e05c6747cad5f450cc991714c746.

## UTF-8, wide streams, locale and Unicode (previous increment)

Shared Bionic UTF-8 conversion, Android state layout, byte-backed wide stream
operations, locale ownership/thread selection, C collation/time and twelve
Unicode classification/case exports now pass independent NDK fixtures in shadPS4.
All 69 host tests pass. Four negative controls reject corrupted encoding,
constant locale width and disabled alphabetic classification. Exact reports,
controls and inventory are in verification.json under text_locale.

The real client registers 697 distinct symbols. Only **three strong imports**
remain unregistered: **strtold_l, fmal, powl**. Loading stops at strtold_l before
constructors/JNI_OnLoad. This removes 33 import gaps, not the later startup,
rendering, input, network or audio requirements. No gameplay/physical PS4 proof.

See runtime/TEXT_LOCALE.md for boundaries: byte-oriented backing streams,
explicit states for concurrent conversion, legacy Bionic encoder behaviour,
C-only formatting/collation and pinned ICU 78.3 / Unicode 17.0 properties.
Next implement actual Android binary128 parsing/arithmetic; native Orbis long
double is extended80 and cannot be forwarded or narrowed safely. Reference
gdtoa sources are being examined under ignored build/gdtoa-reference.

## Shared syslog sink and grouped import plan (previous increment)

openlog/syslog/closelog now route through the real Android log sink. Related
vsyslog/setlogmask exports are tested too. The adapter preserves errno, maps all
priorities, handles borrowed tags/default reset, priority masks, bare %m and
1023-byte message truncation. Unsupported formatting and backend failures are
counted as dropped records; they are never reported as written messages.

Independent NDK tests check actual records and four concurrent workers. A
wrong-priority control is rejected. All 69 host tests pass; final native reports
are in verification.json. API-26 options remain ignored, including pre-API-34
LOG_PERROR. See runtime/SYSLOG.md for limits and linker/IMPORT_PLAN.md for the
exact seven-group partition of the initial 39 missing imports.

The updated inventory has 36 strong imports without registration (previously 39).
The actual client now stops at **ungetwc**, before constructors/JNI_OnLoad.
Next establish shared wide-stream/UTF-8 and locale semantics rather than forwarding
incompatible Android state structures to SDK functions. Native sysinfo and other
previously documented unsupported paths remain unavailable. No gameplay or
physical-console result is established.

## Android abort-message diagnostics (previous increment)

android_set_abort_message now copies the first explanation into immutable
process-lifetime storage. Native allocation failure leaves it unset for retry;
concurrent losers release their copies. NULL, empty strings and errno are handled.
Guest abort/__assert/__assert2 emit the retained text before native abort.

NDK tests race four workers, overwrite source buffers, and read back the full
8192-byte diagnostic in shadPS4. A no-op setter fails fixture 166. Five host
subprocesses verify actual SIGABRT and copied/NULL/empty diagnostics. The native
fatal termination path itself is not re-tested here; there is no debuggerd or
Android tombstone integration. See runtime/ABORT_MESSAGE.md for precise scope.

All 69 host tests pass. Final tests and inventory are in verification.json;
39 strong imports remain unregistered. Actual client loading now
stops at **openlog**, before constructors/JNI_OnLoad. Next handle the syslog
family using real diagnostic output, preserving formatting and errno semantics.
No client startup, gameplay or physical PS4 result is established.

## sysinfo boundary and four integer rounding exports (previous increment)

The four lround/llround float/double exports now have 64-bit return adapters,
errno isolation and FP-control preservation. NDK tests cover halfway cases,
signed boundaries, all rounding modes and invalid exceptions. A zero-result
control is rejected at fixture 731. See runtime/INTEGER_ROUNDING.md.

sysinfo now has an Android 112-byte ABI adapter with real Linux-host data and
atomic output. Native Orbis explicitly returns ENOSYS without modifying output:
**native system statistics remain unsupported**. The client's handling of that
failure is unknown. A false-success control fails fixture 133. See SYSINFO.md.

All 69 host tests pass. Final emulator probe reports and the updated import
inventory are in verification.json: 40 strong imports remain unregistered
(out of 568; 653 provider symbols). Actual loading now stops at
**android_set_abort_message**, before constructors/JNI_OnLoad. Next implement
abort-message diagnostics, then continue locale/wide-character dependencies.
No client startup, gameplay or physical PS4 result is established.

## Complete client import registration inventory (previous increment)

The native client probe records its actual provider registrations, including the
six loader-owned libdl entries verified by dlsym. The audit binds this inventory
to the executed ELF hash and compares all dynamic imports, without running client
code or copying client data. There are 648 registered symbols and 568 strong
client imports; **45 strong imports have no registration**. Eight optional weak
imports are listed separately. This is availability metadata, not implementation
or execution proof. The earlier 51-name count excluded the six built-in libdl
entries; the final count includes them.

See linker/CLIENT_IMPORTS.md and verification.json. Remaining names primarily
cover system statistics, locale/wide characters, logging and numeric conversions.
The actual native load still stops at **sysinfo**, before constructors/JNI_OnLoad.
Next implement system information with a real data source, then work through
the complete inventory. All 69 host tests passed after the entropy change;
subsequent client-probe-only host/native diagnostics also passed their expected
missing-prerequisite checks. No client startup or gameplay is established.

## arc4random_buf from system entropy (previous increment)

The buffer API now uses native random bytes in <=64-byte chunks, with errno
preservation and abort on entropy failure. NDK tests verify exact controlled
bytes, chunk counts, boundaries and a real backend sample; host failure injection
verifies SIGABRT. A zero-output native control fails fixture 25 and was removed.
See runtime/ARC4RANDOM.md and verification.json for final reports and limits.

The actual client now stops at **sysinfo**, before constructors/JNI_OnLoad.
System statistics need an Android ABI adapter and a real native/emulator data
source. Roblox startup, frames and physical PS4 gameplay remain unverified.

## msync for owned anonymous memory (previous increment)

msync now validates flags, rounded ranges, holes and locked invalidation using
the mapping registry. Only private anonymous mappings are currently supported;
they have no file data to flush. Foreign mappings fail rather than using the
emulator's unconditional-success stub. NDK tests check contents/protection and
errors; a false-success control fails fixture 672. Host descriptor tests pass.
See runtime/MSYNC.md and verification.json for final shadPS4 reports.

The actual client advances to **arc4random_buf**, before constructors/JNI_OnLoad.
Next provide cryptographic random bytes from the native random backend; never
substitute the deterministic rand/random provider. No gameplay is verified.

## Guest heap and mallinfo (previous increment)

Guest malloc/calloc/realloc/free now use a separate dlmalloc mspace, with real
Android 80-byte mallinfo statistics and ownership-aware SDK pointer fallback.
OOM retains the original realloc block; bookkeeping and mspace access share a
mutex. Native bridge allocations are excluded from these statistics.

All 69 host tests pass. Native NDK probes check live/free accounting, overflow,
failed realloc, retained contents, SDK ownership and four allocation workers.
A zero-statistics negative control fails at fixture 76 and was removed.
See runtime/HEAP.md and verification.json for final emulator reports.
The actual client next stops at **msync**, before constructors/JNI_OnLoad.
No Roblox frame or physical-console result is established.

## statvfs filesystem-statistics adapter (previous increment)

statvfs now converts a native BSD statistics prefix to Android's 112-byte
record, with separate block/fragment sizes, 64-bit counters/fsid, translated
flags and atomic output. The SDK wrapper leaves output unwritten and is bypassed.
Host descriptor suites pass; native emulator results match an independent
Python os.statvfs reference. Synthetic NDK checks cover large and negative
counters, distinct block sizes and malformed-prefix rejection. The wrong-size
control fails at fixture 655 and was removed.

The emulator now reads real host filesystem statistics via fstatfs/_fstatfs;
its consolidated patch is updated. Physical prefix/version/fsid ABI remains
INFERRED from FreeBSD9, and the native read-only-open path can impose extra
access requirements. Directory-handle rename semantics and unmodelled mount
metadata are documented in runtime/STATVFS.md. The client now stops at
**mallinfo**, before constructors/JNI_OnLoad. Next inspect allocator statistics
ABI; physical PS4 and gameplay remain unverified.

## sched_getcpu native query bridge (previous increment)

sched_getcpu delegates to the native CPU query with Android error translation
and errno isolation. Host tests verify actual placement on two allowed CPUs
and restoration of the probe thread's original affinity. Native link controls
exercise CPU 7/0 and ENOMEM with one call each. A constant-zero adapter control
fails mode 1 at fixture 70 and was removed.

The emulator's own backend still returns constant zero: this is import/adapter
evidence, not physical CPU placement. Initial pre-rebuild tests are excluded;
see runtime/GETCPU.md and the ledger for fixed-build reports. The actual client
next stops at **statvfs**, before constructors/JNI_OnLoad. Next inspect filesystem
statistics ABI and native statfs support. Physical PS4/gameplay remain unverified.

## ISO C _Exit and no-flush verification (previous increment)

_Exit now aliases the existing native _exit provider. The NDK fixture imports
both names and invokes _Exit with a blocked worker still alive. Host and native
emulator tests verify statuses 0/37/255/293/-1, no guest/native finalizers and an
empty file despite pending userspace-buffered output. A normal-exit control runs
both callback classes and flushes the marker, and is correctly rejected.

See runtime/FINALIZERS.md and the ledger. The actual client next stops at
**sched_getcpu**, before constructors/JNI_OnLoad. Inspect native CPU-number
semantics and avoid confusing an emulator's host CPU with a physical PS4 CPU.
No physical console or gameplay result is established.

## Interface index-to-name bridge (previous increment)

if_indextoname now performs bounded BSD interface enumeration plus the existing
name-to-index query, with variable-size record validation and output committed
only after success. Host and emulator lookup match four real reference
interfaces in both directions, with errno, output canaries and fd counts intact.
The wrong-name control fails fixture 40 and was removed.

The emulator needed SIOCGIFCONF dispatch and host-getifaddrs-to-BSD record
translation; the consolidated patch is updated and reverse-apply checked.
Physical ioctl availability remains INFERRED from FreeBSD 9. Large-list growth,
malformed-record injection and rename races remain untested. See runtime/INET.md
and the ledger. The real client now stops at **_Exit**, before constructors and
JNI_OnLoad; inspect the existing immediate-exit provider next. No gameplay or
physical PS4 result is established.

## pthread_setschedparam target-thread bridge (previous increment)

The pthread provider now sets Android OTHER priority zero on a live native
thread handle, preserving an existing native OTHER priority or selecting 900
when changing policy. Errors return directly without changing guest errno.
Host and emulator tests cover a parent changing its worker, self-setting,
independent native readback, untouched parent, invalid inputs and injected EPERM.
A removed-backend control fails target readback at 58 with zero native calls.

See runtime/PTHREAD_SET_SCHED.md and the ledger. The emulator stores policy and
priority but does not fully implement scheduling enforcement; physical PS4 is
unverified. The actual client now stops at **if_indextoname**, before constructors
and JNI_OnLoad. Next audit interface-index/name translation through the existing
network provider. Other policies and real-time priority translation remain gaps.

## Android ldiv return ABI (previous increment)

ldiv now returns the 64-bit quotient/remainder structure expected by Android.
Fifteen NDK cases cover signs, extreme values and values above 32 bits, with
unchanged errno. The swapped-field control fails fixture 47 and was removed.
The first guest run passed but the runner rejected a changed final log marker;
the original marker is restored and final verification uses a separate ldiv line.

See runtime/LDIV.md and the ledger. The actual client now stops at
**pthread_setschedparam**, before constructors/JNI_OnLoad. Next extend the
existing thread/scheduler adapters with correct Android policy/priority and
pthread direct-error semantics. Physical PS4 and gameplay remain unverified.

## Native pipe provider (previous increment)

Android pipe now creates real native endpoints, publishes output on success
and translates kernel errno separately from SDK errno. Host descriptor suites
and the native emulator probe verify byte streams, access modes, default flags,
nonblocking EAGAIN, EOF and closed-descriptor errors. Injected EMFILE preserves
output; swapped endpoints fail fixture 620. The control was removed.

See runtime/PIPE.md and the ledger for evidence and limitations. The actual
client now stops at **ldiv**, before constructors/JNI_OnLoad. Next implement
and verify the Android x86-64 quotient/remainder return ABI. Physical console,
client startup and gameplay remain unverified; earlier limitations still apply.

## Android ptrace ABI and native unavailable boundary (previous increment)

Host ptrace now supports the Android calling convention with correct handling
of a successful -1 peek value. The NDK fixture verifies real child tracing,
peek/poke/readback/continue/exit and ESRCH after reap. Native PS4 has no tracing
backend: it explicitly returns ENOSYS without touching output. Whether the
client can tolerate this is unknown; import resolution is not tracing support.

Host and native emulator process probes pass. False native success is rejected
at fixture 115; the control was removed. See runtime/PTRACE.md and the ledger.
The actual client next stops at **pipe**, before constructors/JNI_OnLoad.
Audit the SDK pipe binding, descriptor ownership, errno and EOF/nonblocking
semantics next. All prior runtime and physical/gameplay limitations remain.

## Vectored writes and pread64 (previous increment)

writev now forwards ordinary descriptors once, preserves short counts and
translates native kernel errno independently of SDK errno. Virtual counters
handle vectors separately with successful-prefix semantics. pread64 uses the
existing 64-bit pread implementation; the NDK fixture reads above 8 GiB.

Host descriptor suites and native emulator probes pass. The short-write
negative control fails at fixture 587 and was removed. See runtime/WRITEV.md
and verification.json for evidence and limitations. The real client now stops
at **ptrace**, before constructors/JNI_OnLoad. Audit Android tracing requests
and the native process model before adding that provider; no tracing behaviour
or client startup is established. Physical PS4 and gameplay remain untested.

## Android uname identity adapter (previous increment)

The shared libc provider exports uname with an independent 390-byte Android
six-field layout. Host builds use real uname; native builds query six read-only
sysctl strings. Values are bounded and NUL-validated, truncated to 64 bytes plus
NUL, and committed atomically only after complete success. SDK/kernel errno
are preserved separately. No Android kernel identity or machine name is invented.

Host real identity and NDK controlled-reader tests pass. The emulator still lacks
sysctlbyname: production native lookup returns EIO with unchanged output. Native
successful identity retrieval/physical-console ABI remain unverified. Seven
reader modes exercise layout/offsets, truncation, empty fields, partial errors,
invalid final field, absent output and oversized length. Removing NUL validation
fails mode 2 at fixture 15; control removed. See runtime/UNAME.md and ledger uname.

Actual client now stops at **writev**, before constructors/JNI_OnLoad. Next audit
Android iovec layout, native vectored I/O, count/total-size bounds, partial writes
and virtual descriptor ownership. Earlier exec/wait/allocation gaps and native
thread-name instability remain outstanding alongside physical/gameplay testing.

## Exec unavailable boundary and current-thread scheduler queries (previous increment)

execv/execve now explicitly return ENOSYS on both platforms because no Android
executable/process-replacement backend exists. Native exec is not substituted.
NDK finalizer tests verify unchanged argument/environment buffers, PID and fork
callback counts; native errno remains private. This resolves imports, not actual
process replacement. A fabricated success fails fixture 116.

sched_getscheduler queries the real current native thread and translates policy
identity. sched_getparam maps native OTHER to Android zero and refuses native
real-time priority translation with ENOTSUP/unchanged output. Target zero/current
TID, errors, canaries and before/after normal-policy change readback pass host and
native tests. Fake policy 42 fails 36; leaked native priority 900 fails 44. All
controls removed. See runtime/EXEC_QUERY.md and verification.json exec_queries.
Physical scheduling enforcement and RR query coverage remain unverified.

Actual client progressed execv -> sched_getscheduler -> sched_getparam ->
**uname**, still before constructors/JNI_OnLoad. Next audit Android utsname layout
and real native identity availability; SDK uname is already known to be a stub
from hostname work. Do not fabricate an Android kernel identity. Startup,
gameplay, native exec/wait/allocation and physical PS4 tests remain outstanding.

## Android waitpid host implementation/native unavailable boundary (previous increment)

The provider exports waitpid with option validation, preserved host errno and
unchanged guest status on no-event/error. Host Linux waits use actual children
and copy status only for a positive PID. ECHILD maps to Android 10. Host tests
cover pending/exit42/SIGTERM/null-status/reaped-child errors with canaries.

Native waiting is explicitly UNIMPLEMENTED and returns ENOSYS. SDK waitpid
routes to wait4/_wait4; emulator wait imports are unavailable and their zero stub
would falsely report a pending child. Native BSD status/signal translation and
child ownership must be established before enabling this backend. Native tests
cover blocking/nohang/null-status refusal. A fake zero return fails at 86;
control removed. See runtime/WAITPID.md and verification.json waitpid.

Actual client now stops at **execv** before constructors/JNI_OnLoad. Next inspect
Android executable loading/process replacement and guest paths; native exec of
an Android binary is not automatically compatible. Client startup, native child
waiting/allocation, physical-console execution and gameplay remain outstanding.

## sched_setscheduler current-thread NORMAL bridge (previous increment)

The provider validates Android target/policy/priority and maps native failures.
Linux uses sched_setscheduler. Orbis supports target zero/current getthreadid
with NORMAL/zero through real scePthreadGetschedparam/Setschedparam calls. Native
OTHER policy 2 retains its priority when already selected, otherwise uses the
native default 900. These native values are evidenced by the emulator sources;
physical policy semantics remain INFERRED. Non-self targets, reset flags and
other native policies return ENOTSUP pending a validated mapping.

Host and native scheduler probes verify two real setter calls in an isolated
NDK worker, independent native/Android readback, errors and errno isolation.
Parent policy remains unchanged. Injected native denial maps EPERM. Omitting the
native mutation fails readback at 28 with zero setter calls; control removed.
The emulator setter updates attributes but has a TODO for scheduling enforcement,
so no scheduling-performance claim follows. See runtime/SCHED_SET.md and ledger
sched_set. Earlier mutex-suite name mismatch at 121 remains unresolved.

Actual client relocation now stops at **waitpid**, before constructors/JNI_OnLoad.
Next inspect child-process support, wait status encoding, native wait interfaces
and guest signal/error translation. Client startup, gameplay and physical PS4
validation remain outstanding; native allocation is also still unavailable.

## Android scheduling priority range queries (previous increment)

The libc provider exports sched_get_priority_min/max using Android policy values:
FIFO/RR 1..99, NORMAL/BATCH/IDLE/DEADLINE/EXT zero; invalid/reset-flag policies
return -1/EINVAL without leaking native errno. Current NDK constants and audited
Android16-6.12 source establish the query domain. This does not implement native
scheduling policies or map Android priorities to the Orbis scale.

Four NDK workers and host tests pass. A maximum changed to 767 fails all four
workers at 601; normal source restored. The first native run passed new range
checks but failed the existing parent-assigned thread-name check at 121. The
unchanged repeat passed; cause remains unresolved and the test was not relaxed.
See runtime/SCHED_RANGES.md and verification.json scheduler_ranges for all runs.

Actual client now stops at **sched_setscheduler** before constructors/JNI_OnLoad.
Next audit target thread IDs, native policy mapping and privilege/error handling;
do not claim a policy change from a successful constant-return stub. Client
startup, physical PS4 execution and gameplay remain unverified.

## posix_fallocate error and descriptor boundary (previous increment)

The libc provider exports posix_fallocate/posix_fallocate64 with Android direct
error returns and preserved guest/native errno. Negative ranges, overflow and
negative descriptors are rejected; virtual event/epoll/timer handles cannot be
passed to native allocation. Host allocation and file preservation tests pass.
The SDK allocator is an ENOSYS stub returning -1, so native allocation remains
unavailable; the adapter reports Android ENOSYS honestly without changing files.
No ftruncate fallback claims reserved storage. See runtime/FALLOCATE.md.

Host descriptor/readonly tests and native descriptor tests pass. Event counter
refusal preserves its pending value. Forwarding raw SDK -1 fails NDK fixture
548; control removed. Exact reports/hashes: verification.json posix_fallocate.
Actual client now stops at **sched_get_priority_max** before constructors or
JNI_OnLoad. Next implement Android policy priority-range queries independently
of Orbis's inverted native priority scale. Native allocation success, client
startup, gameplay and physical PS4 validation remain outstanding.

## Android ilogb exponent extraction (previous increment)

The shared libm provider exports ilogb through integer binary64 decoding.
Android zero returns -INT_MAX; NaN/infinity return INT_MAX. Normal/subnormal
exponents, errno and floating-point status are handled without host-libm calls.
Four NDK workers cover all normal exponent fields and subnormal leading-bit
boundaries, both signs, special values, rounding modes and DAZ/FTZ: 399,808 calls.
Host and native emulator tests pass. A wrong INT_MIN zero sentinel fails all four
workers at 550; control removed. The finitef test now starts invalid clear instead
of already set, closing a gap in its earlier exception-preservation evidence.
See runtime/ILOGB.md and verification.json ilogb for reports and source hashes.

Actual client relocation now stops at **posix_fallocate**, before constructors or
JNI_OnLoad. No frame/gameplay or physical-console proof. Next audit the native
allocation API and descriptor ownership/errno contracts. ftruncate alone does
not guarantee reserved storage and must not masquerade as successful allocation.

## finitef classification and erff adapter (previous increment)

The shared libm provider exports finitef using integer binary32 classification,
so signalling NaNs do not raise invalid or change errno/MXCSR. Four NDK workers
check both signs, every exponent and five fraction patterns under all rounding
modes with DAZ/FTZ on/off: 81,920 imported calls, not an exhaustive bit-pattern
sweep. Host and native emulator checks pass.

erff uses the existing gradual-underflow/errno wrapper. Nine finite reference
inputs, signed zero, infinities, NaN and both signed minimum subnormals pass on
host and emulator. Inverting finitef classification fails all four workers at
500; forwarding erff without the wrapper fails all four at 530 (subnormal loss).
Both controls removed. See runtime/FINITE_ERF.md and verification.json finite_erf.

Actual client relocation progressed finitef -> erff -> **ilogb**. Constructors,
JNI_OnLoad, frames/gameplay and physical PS4 remain unverified. Next audit ilogb
against Bionic: its vendored s_ilogb.c explicitly avoids signalling for NaN/inf,
so do not blindly forward host libm domain-error behaviour. Check Android
FP_ILOGB0/FP_ILOGBNAN and subnormal exponent handling before exporting it.

## Android thread attribute priorities (previous increment)

pthread_attr_setschedparam/getschedparam now retain Android's signed integer
priority in the external attribute registry. Native attribute memory and native
priority scales are not forwarded. Bionic stores even out-of-range integers;
default NORMAL/legacy attributes inherit scheduling without applying that value.
Snapshots from getattr_np capture the existing query adapter's result, including
an explicit ENOTSUP for native policies without a validated mapping.

Host and native NDK tests pass for storage, canaries, errno, destroyed objects
and creation. Host child queries return OTHER/zero. All five emulator child
queries return ENOTSUP, with matching snapshot failures and untouched output.
An initial test incorrectly required OTHER for every native child and failed 130;
this is a measured native mapping limitation, not real-time scheduling proof.
Discarding the stored priority fails result 32; control removed. See
runtime/ATTR_SCHED.md and verification.json attr_sched for reports and hashes.

Actual client relocation now stops at **finitef**. No constructors/JNI_OnLoad,
frame, gameplay or physical-console proof. Next implement the float classification
export with NDK tests for finite/subnormal/NaN/infinity and floating-point status.
Policy/inheritance setters and real-time mapping remain separate outstanding work.

## Android gethostname adapter (previous increment)

The libc provider exports gethostname with Bionic short-buffer semantics: include
NUL or return Android ENAMETOOLONG without touching the destination. Private
sentinel-filled storage rejects malformed or missing backend output. Native PS4
uses read-only kern.hostname via sysctlbyname; SDK uname is an ENOSYS stub.
Kernel errno and SDK errno are preserved independently.

Host real-query and NDK fixture tests pass. Native emulator controlled-reader
fixtures pass for exact/short buffers, empty and maximum names, errno isolation,
permission errors and malformed output. Removing the capacity check fails mode 0
at result 17; restored final mutex and client diagnostic runs pass. The emulator's
actual sysctlbyname is unimplemented and returns no output: the adapter correctly
returns EIO, not a fabricated hostname. Physical PS4 name retrieval is unverified.
See runtime/HOSTNAME.md and verification.json hostname for evidence and limits.

The actual client now stops at **pthread_attr_setschedparam**, before constructors
or JNI_OnLoad. No client startup, frame or gameplay proof. Next extend the existing
attribute registry in runtime/thread.cpp with Android scheduling semantics and
explicit native priority translation; do not forward guest/native structs blindly.

## Android localeconv layout (previous increment)

The shared libc provider now exports localeconv using a separate Android x86-64
lconv structure (96 bytes, 8-byte alignment, ten pointers and fourteen signed
char fields). It returns Bionic's C formatting: decimal point '.', other strings
empty, and numeric/monetary sentinels 127. Constant initialisation provides stable
process-lifetime storage without allocation, native locale forwarding or errno
changes. No setlocale/newlocale/uselocale support is claimed by this change.

The NDK fixture uses real locale.h fields and static layout assertions; it checks
all strings/sentinels, repeated structure/string pointer identity and errno.
The four existing Android errno workers repeat the locale test. Host bionic_mutex
and native emulator checks pass. Corrupting the final sentinel fails result 43;
control removed. Exact reports/hashes: verification.json localeconv and
build/locale-final-suite.log. See runtime/LOCALE.md for Bionic source provenance.

Actual client now stops at **gethostname**, before constructors/JNI_OnLoad.
Discovery: build/locale-first-client.log. SDK libc.a defines gethostname and uname;
NDK/native headers both declare gethostname(char*,size_t), but kernel/emulator
availability, truncation/NUL handling and Android errno translation still need
measurement. Do not publish the machine's hostname in test output. No Roblox
frame/gameplay or physical-console proof.

## erfcf Android math adapter (previous increment)

The shared libm provider exports erfcf through the existing errno/gradual-underflow
wrapper. The SDK implementation is present in libc.a, not libm.a. Four NDK guest
workers verify reference values, subnormal tail, infinities/NaN/signed-zero input,
MXCSR controls/sticky flags and guest/native errno isolation. Host bionic_mutex
also passes. Bypassing the wrapper makes erfcf(9.5) zero on PS4 and fails all four
workers at result 388; the normal wrapper retains the subnormal result.

The initial reference test was too strict at erfcf(10): it required correctly
rounded bits 1, whereas the SDK returns bits 2. A local build of the fetched
Bionic algorithm also returns bits 2. Keep the SDK implementation; the corrected
test accepts 1 or 2 there but rejects zero. This is not a claimed SDK bug or an
actual Android-device result. See runtime/ERFC.md and verification.json erfcf.

The actual client now stops at **localeconv**, before constructors/JNI_OnLoad.
Discovery: build/erfc-compatible-client.log. Next inspect NDK/Bionic struct lconv,
current locale/setlocale policy and pointer lifetime; do not forward a native
lconv without checking its layout and Android semantics. No Roblox frame,
gameplay or physical-console proof. Final reports: build/erfc-final-suite.log.

## Polygon offset and complete GL import resolution (previous increment)

The ordinary provider/proc lookup now exports glPolygonOffset (147 entries).
Factor/units and enable state are retained and queryable. The native helper emits
front/back offset enable, D32 float depth format and GCN slope scaling before an
offset draw, then disables bias afterwards so internal clear/copy draws do not
inherit it. It uses the existing filled/unculled triangle pipeline convention;
no SDK, donor or emulator sources changed. See graphics/POLYGON_OFFSET.md.

NDK GPU depth tests cover positive/negative units, positive/negative slope with
an opposing depth separation (detects incorrect 16x scale), both windings,
disabled-state comparisons and retained state. The unscaled-slope control fails
line 53 with red instead of green and GL_NO_ERROR. Existing renderbuffer,
compressed-subimage/mip, GL and EGL regressions are retained. Exact reports and
hashes: verification.json polygon_offset; build/polygon-offset-final-suite.log.

The actual official client now refuses relocation at **erfcf**. All its currently
imported GL names resolve, but this is not full GLES conformance or startup.
Initial discovery: build/polygon-offset-client-discovery.log. Next inspect the
libm provider and SDK implementation for erfcf, verify NDK ABI/numeric behaviour,
then rerun the actual client. SDK math.h declares erfcf/erfc/erfcl; verify symbols
rather than assuming the implementation is linked. No constructors/JNI_OnLoad,
Roblox frame, gameplay or physical-console proof.

## Compressed base subimages (previous increment)

The ordinary provider/proc lookup now exports glCompressedTexSubImage2D
(146 GLES entries). It reuses the BC1/BC2/BC3 decoder, stores the original
compressed format, validates block alignment/edges and byte count, then updates
the RGBA shadow through the existing revision-aware subimage path. Invalid
updates leave pixels unchanged. Uncompressed base replacement clears compressed
format metadata. This remains a bounded 2D/base-level path; no S3TC extension is
advertised and compressed mip levels/cube faces remain unsupported.

NDK GPU tests cover all four S3TC enums, 8x8 and 6x5 storage, partial edge blocks,
BC2/BC3 alpha, untouched texels, refreshed snapshots, unpack-state preservation,
zero-area updates, invalid alignment/size/bounds/format and uncompressed replacement.
The skipped-update control fails line 43 with red instead of green. Final GL/EGL,
renderbuffer/mip regressions and client diagnostics are recorded in
verification.json compressed_subimages and build/compressed-subimage-final-suite.log.

The actual client now stops at **glPolygonOffset**, the last currently absent GL
import. Discovery: build/compressed-subimage-client-discovery.log. Next implement
factor/units storage/query, enable-state integration and actual depth bias;
ps4gl currently stores polygon_offset_fill but does not apply bias in pipelines.
The donor exposes vkCmdSetDepthBias, but its pipeline enable and GNM scale/units
semantics still need inspection and independent depth-tested pixel validation.
Resolving this final GL import does not establish a working runtime or startup.
No constructors/JNI_OnLoad, Roblox frame/gameplay or physical-console proof.

## Shader compiler release hint (previous increment)

The shared GLES provider/proc lookup now exports glReleaseShaderCompiler
(145 entries). It preserves process-wide compiler initialisation: compile/link
already delete their temporary glslang shader/program objects. ES defines this
as a resource hint, not a requirement to destroy the compiler. With no compiler
callback configured it reports INVALID_OPERATION.

The Android GL guest releases before first compilation, between shader stages,
after linking, and between draws. It checks retained error state, subsequent
compilation/linking and unchanged red/green GPU pixels from the existing program.
A deliberately destructive compiler-finalisation control fails the first compile
(result 1). Normal GL and EGL probes pass. Evidence: verification.json
shader_compiler_release; build/compiler-release-final-suite.log.

The actual client now stops at **glCompressedTexSubImage2D**. Initial discovery:
build/compiler-release-client.log. Import comparison also identifies glPolygonOffset
as the other remaining absent GL import; this does not predict successful startup.
Next extend the existing S3TC decoder (ps4gl-s3tc.inc) to validated subregions:
retain the original compressed format (currently only a boolean is stored), check
block alignment/edge rules, preserve untouched texels and reject invalid updates
without changing existing storage. Then verify pixels through the NDK loader and
rerun the real client. No constructors/JNI_OnLoad or physical-console/gameplay proof.

## Shared mip generation and cube sampling (previous increment)

The ordinary provider/proc lookup now exports glGenerateMipmap (144 GLES entries).
Six-face CPU generation, padded atlas sampling, retained lower levels, linear
edge filtering and 1x1/256x256 cube limits pass native emulator GPU readback.
The 2048 2D and GPU-authored-base tests remain. All mip snapshots now explicitly
use micro tiling throughout; cube diagnostics exposed the emulator's inconsistent
macro-to-micro path despite earlier selected 2D samples passing. No emulator,
SDK or donor changes. See graphics/MIPMAPS.md and verification.json.

The actual private Android client now refuses relocation at
**glReleaseShaderCompiler**. Discovery log: build/mipmap-shared-client-discovery.log.
Next implement its resource-release hint against the compiler lifecycle, verify
compiled programs survive and subsequent compilation still works, then rerun the
actual client to discover the next missing prerequisite. Compiler temporary
shader/program objects are already deleted after each compile/link; process-wide
initialisation remains until ps4glGLSLFinalize. Do not blindly finalise it while
GL contexts still depend on it. No constructors/JNI_OnLoad, frame, gameplay or
physical-console proof. Older sections below describe earlier increments.

## 2048 mip chains and filter interpolation (previous increment)

The candidate now generates/samples full twelve-level 2048x2048 2D chains.
The max-size test found that OpenGNM's initial coordinate context retained a
larger tile mode for a 64x64 mip; its bounds guard rejected offset 16640 in a
16384-byte surface. The local uploader now uses SurfaceInfo.tilemode and passes
nonuniform samples from that exact level, plus the generated 1x1 result.
No SDK/donor file was modified. Tiled allocation cap is now 32 MiB.

All four mip minification enums have GPU between-level filtering evidence:
linear mode produces 106/149 blends at scales 1.5/3, nearest mode pure levels.
Forced-nearest control fails line 65. Existing stale-shadow, no-generation,
base-clamp controls and GL/EGL/client checks remain. See graphics/MIPMAPS.md and
verification.json mip_limits_filter_candidate. The NDK maximum-image input uses
static storage; its attempted malloc import was unavailable in the shared libc,
so no unrelated allocator adapter was added just for the fixture.

Next: cube chains and their sampling before exporting generation. The ordinary
client still stops at **glGenerateMipmap**. No physical-console/client-start proof;
explicit shader LOD bias still fails PSBC, and within-level bilinear edge cases
and resource failures are not exhaustively tested.

## GPU-authored mip bases (previous increment)

GPU base capture is now integrated with candidate generation and mip-filtered
sampling. The frame owner submits pending work before direct texture readback;
framebuffer and pack state are preserved. Offscreen pass/copy writes invalidate
the shadow/revision. New base samples see those writes, but lower levels retain
their generated contents until explicit regeneration. Captures happen before a
new sampled draw starts its pass; non-mip borrowed render-target sampling remains.

NDK GPU checks cover red/blue clear reduction, green base versus retained purple
mips, generation while another FBO is bound, shader-written yellow and GPU-copied
magenta bases. Stale-shadow control fails line 68 with wrong pixels and no GL
error. See graphics/MIPMAPS.md and verification.json gpu_base_mip_generation_candidate.

Production client remains at **glGenerateMipmap**: only the candidate harness
registers it. Next finish cube chains, 2048 size coverage and fractional mip-filter
pixel tests before shared export. Current 2D limit is 1024, capture is synchronous,
and PSBC explicit LOD bias remains unsupported. No physical-console/client-start
proof. SDK and donor checkouts were not modified.

## Owned mip generation candidate (previous increment)

Candidate glGenerateMipmap now owns and reduces CPU-authored 2D mip chains through
Android GLES. NDK GPU tests cover checkerboard reduction, retained lower levels
across a base subupdate, fresh generation/cache revision, 1x8 and 1x1 chains,
ES2 NPOT/compressed rejection, and deletion/reset accounting. The no-generation
control fails the first mip draw; the upload sampler clamp control remains.
See graphics/MIPMAPS.md and verification.json owned_mip_generation_candidate.

Production client still stops at **glGenerateMipmap**: the function is registered
only in the candidate harness, not gl_exports.inc or ps4glGetProcAddress. It
currently rejects render-target bases and cube targets explicitly. Next integrate
synchronized GPU base capture without reading stale CPU shadows; sampling after
later FBO writes needs corresponding base freshness/cache handling. Then verify
cube chains, 2048 dimensions and fractional mip filters before shared export.
Do not conflate CPU-generated NDK GPU pixels with GPU-authored base capture.

## Native tiled mip upload (previous increment)

A native upload candidate now owns a multi-level optimal-tiling RGBA8 image,
using OpenGNM per-level/per-pixel address calculations reused from Doom3. The
renderer samples all five levels (16x16 down to 1x1) with distinct verified GPU
colours using implicit derivatives. The base-only sampler control must fail at
level 1. See graphics/MIPMAPS.md and verification.json native_mip_upload_candidate.
The fixture lives in renderbuffer_probe after the existing NDK GPU tests, and
uses an injected native cache entry; normal GL texture storage is unchanged.

Client remains at **glGenerateMipmap**. Next integrate bounded owned mip storage,
real reduction/generation, sampler filters, mutation/cache invalidation and
GPU-authored base contents, then test through Android GLES before export.
Upload limits: 1024x1024, eleven levels, one 2D RGBA8 layer/sample, 16 MiB allocation.
Explicit texture2D bias currently fails native PSBC fragment compilation (result 7)
although GLSL compiles; implicit LOD works. Preserve that limitation separately.
No SDK/donor modifications or physical-console/client-start evidence.

## Shared renderbuffer exports and RGB alpha (previous increment)

RGB565 now uses RGBA8 backing with permanently one physical alpha, preserving
source-alpha blending and correct destination-alpha factors. NDK GPU tests cover
first draw before clear, masks, scissor, copies and RGBA switching. All eight
renderbuffer functions are registered in the ordinary GLES table and proc lookup;
the test harness no longer adds candidate functions. The native provider has
143 exports. See graphics/RENDERBUFFERS.md and verification.json shared_renderbuffers
for final reports, repetitions, pixel controls and GL/EGL regressions.

The actual client now stops at **glGenerateMipmap**, before constructors/JNI_OnLoad.
Discovery evidence: build/renderbuffer-rgb-client-discovery.log. No physical
console deployment, client frame or gameplay has been demonstrated.

Next: real texture mip chains. ps4gl-texture-vulkan.h currently allocates one
level, uploads one level, creates a one-level view, and clamps sampler LOD to zero.
PS4GLTexture owns only a base image, and nonzero glTexImage2D levels are rejected.
Reuse reviewed Doom3 static mip tiling/upload and Halo multi-level images from
REUSE.md; generation needs bounded storage, cache invalidation, sampler filters,
GPU-authored base contents and pixel verification at different LODs before export.
Renderbuffer limits: color attachment required; one shared DS image per FBO;
separate simultaneous depth/stencil images and RGB texture attachments unsupported.

## Shared depth/stencil renderbuffers (previous increment)

The native candidate now owns depth/stencil images independently of color.
D16, S8 and packed D24/S8 requests use real D32/S8 storage with actual bit queries;
only logically attached aspects enable tests/clears. Color/depth framebuffer
combinations and old image generations retire at the existing frame fence.
Attachment queries and format/dimension completeness are implemented; incomplete
read/copy operations fail explicitly. Color plus one DS image is supported;
depth-only FBOs and two distinct simultaneous DS images are unsupported.

Three extended NDK GPU runs pass, including shared depth/stencil contents across
FBOs, packed aspects, deletion/name reuse and invalid combinations. Forced-ALWAYS
depth/stencil controls fail with wrong pixels at lines 46/66; skipped clear fails
line 22. Existing GL/EGL and real-client diagnostics pass. See
ports/orbis/graphics/RENDERBUFFERS.md and verification.json
shared_depth_stencil_candidate. Production exports remain absent, so client still
stops at **glBindRenderbuffer** before constructors/JNI_OnLoad. No physical proof.

Next: RGB565 logical absent-alpha behavior. The pinned Vulkan driver lists 565
formats as texture-only, so do not blindly use those as color targets. Consider
higher-precision RGB backing with persistent physical alpha=1, disabled alpha
writes, correct clear/readback/copy semantics and destination-alpha blend factors;
shader source alpha must still participate in blending. Verify pixels, then export
the candidate GL functions and re-run the actual client.

## Color renderbuffer candidate (previous increment)

Native-only renderbuffer_probe now verifies real color GPU clears and shader
triangle rendering, resize, attachment identity across deletion/name reuse,
texture namespace separation, zero-size completeness, object limits and context
reset cleanup. Three runs pass; skipped-second-clear control fails line 22;
existing GL/EGL regressions pass. See graphics/RENDERBUFFERS.md and
verification.json color_renderbuffer_candidate for exact scope and reports.

RGBA4/RGB5_A1 use actual RGBA8 storage with 8-bit component queries. Objects have
separate names and retained attachment slots, and GPU collection tracks their
storage. RGB565 and depth/stencil formats remain explicit errors. Seven functions
are registered only in this candidate harness; neither the production GLES table
nor dynamic procedure lookup advertises them yet. The real client still stops at
**glBindRenderbuffer**, before constructors/JNI_OnLoad. No physical PS4/gameplay.

Next: move depth/stencil storage out of its current private color-target owner
into shareable renderbuffer objects, cache framebuffer combinations correctly,
and verify depth/stencil contents across attachment changes. Add RGB565 absent
alpha behavior and attachment queries before shared export. Do not simply set
owned_depth_stencil on a color texture: that loses independent attachment identity.

## Android property lookup (previous increment)

Shared libc now exports __system_property_get with immutable Cordial/orbis/x86_64
identity properties and AOSP absence behavior: unknown keys write NUL and return
zero without touching later buffer bytes or errno. No fabricated Android API,
release, security or SoC values. Only get is currently imported by this client.
See ports/orbis/runtime/PROPERTIES.md for exact table, contract and provenance.

The NDK property fixture runs inside auxiliary_probe, including two-thread
repetition, canaries, long/case-sensitive names and errno. Empty-all-properties
controls fail on host and emulator. Evidence: verification.json
android_property_lookup. The official client now refuses relocation at
**glBindRenderbuffer**, before constructors/JNI_OnLoad; no physical PS4/gameplay.

Next: implement real GLES renderbuffer objects/storage/attachments. The existing
reuse audit points to ScummVM depth/stencil allocation, but that private storage
is not GL object semantics. See ports/orbis/graphics/REUSE.md and gl_bridge.c;
test actual color/depth/stencil behavior and attachment lifetime before export.

## Android monotonic timer exports (previous increment)

Shared libc now exports timerfd_create/settime/gettime. Android CLOCK_MONOTONIC
maps to native Orbis clock 4; flags and errno are translated explicitly. The
32-byte x86-64 itimerspec ABI is checked, and settime snapshots input before old
value copyback so aliased arguments work. REALTIME/BOOTTIME/alarm clocks remain
explicitly unsupported; this is not wall-clock jump or suspend support.

Timer identity uses the pinned implementation's exact vtable. Shared read returns
real 64-bit expiration counts; fcntl/FIONBIO change logical nonblocking state.
Close removes epoll watches before descriptor release. Invalid write/positioned
I/O and unsupported stat/stdio/ownership operations are rejected explicitly.
Poll uses the existing managed queue translation; select uses that path when a
timer or epoll descriptor is present, preserving per-set counts for mixed waits.
The private poll adapter accepts the extra wake fd at the 65535-guest-fd limit.

The NDK fixture in epoll_probe now checks timer ABI/flags/errno, periodic counts,
alias copyback, past absolute deadlines, blocking read, poll/select, mixed
socket/timer select, ioctl and pending-close. Dropping the interval must fail its
count check. Evidence: verification.json android_timer_shared_export. Native
emulator tests are not physical-console proof.

At this earlier increment the official client advanced from timerfd_create to
__system_property_get. The property increment above supersedes that blocker.
Concurrent close/reuse, bad non-null guest pointers, resource exhaustion and
sub-millisecond timing are not certified. No playable client or game PKG yet.

## Timer-to-epoll integration (previous increment)

The retained timer_epoll_probe now passes on host and native Orbis emulator.
The emulator supplies FreeBSD 9 kqueue_stat metadata (zeroed, S_IFIFO) and maps
watched child queues to owned duplicates of their actual pollable descriptor.
The duplicate lives in the watch record and is released on removal/close.

Host-only host_nested.cpp performs equivalent queue metadata/ioctl translation
and retains duplicate readiness descriptors for nested watches. It never holds
its watch mutex over a blocking kevent. The libkqueue lookup now validates the
live public pipe inode against its read end, preventing asynchronous stale map
entries from identifying a reused fd as a queue. SDK and submodule unchanged.

The integration probe is now a normal host test. It covers repeated level
readiness, one-shot/rearm, count reads, disarm, pending-close and sixteen further
create/register/expire/close cycles. Dropping the period still fails the count
control. See verification.json native_timer_epoll_integration for final reports.

The integration also exposed a libkqueue EV_ENABLE|EV_RECEIPT bug: after
enabling, it fell through into a filter modify that can fail without setting
errno. A seeded-errno upstream regression fails before the narrow fix and passes
after it. This is a host-verifier fix, not a console SDK change.

At this earlier stage Android timerfd exports were absent and the client stopped
at timerfd_create; the increment above supersedes that status. CLOCK_REALTIME
remains ENOTSUP. Simultaneous
queue destruction/reuse, arbitrary cyclic/deep nesting, resource exhaustion and
exact child-queue event counts remain unverified. No physical PS4/gameplay proof.

## Native monotonic timer implementation (previous increment)

Pinned epoll-shim timerfd.c/timerfd_ctx.c now build as internal prefixed symbols,
with a narrow build-local patch: monotonic clock only (REALTIME returns ENOTSUP),
no fabricated sysctl clock-step data, positive millisecond rounding including
past deadlines, and logical NONBLOCK read state without mutating the kqueue fd.
The realtime monitor boundary aborts on an impossible nonzero request; monotonic
creation cannot reach it. No Android timerfd exports are added.

Registry ownership now compares the private epoll vtable exactly via epoll_impl.c,
rather than treating all shim descriptors as queues. The shared descriptor I/O
provider still needs timer-aware read/flags/metadata wiring before export.

The standalone timer_native_probe covers errors, kind discrimination, errno,
CLOEXEC, nonblocking and blocking reads, gettime, relative/past-absolute timers,
periodic accumulated counts, disarm and close. A dropped-period control must fail.
At this earlier increment timer_epoll_probe retained the nested queue
readiness/metadata failure. The integration above resolves it; the original
failure reports remain in the historical ledger.

Evidence: verification.json native_monotonic_timer. Client remains at
timerfd_create; no constructors/JNI_OnLoad, physical PS4 or gameplay proof.

## Native kqueue timer prerequisite (previous increment)

The independent emulator now accepts positive-millisecond EVFILT_TIMER events
with arbitrary identifiers and zero fflags, backed by actual libkqueue timers.
Other timer units and nonpositive intervals are explicitly rejected pending
validation. The native kqueue probe now checks poll wake, elapsed-time bounds,
one-shot removal, accumulated periodic counts, delete, rearm and opaque tokens.
The control CORDIAL_KQUEUE_ZERO_TIMER_COUNT corrupts returned counts and must
fail. Existing Sce/GPU queues retain their backend.

This is the prerequisite for timerfd, not an Android timerfd export. Client
remains at timerfd_create. Reusing pinned epoll-shim timerfd.c/timerfd_ctx.c
requires a build-local adaptation: CLOCK_MONOTONIC native ID 4, millisecond
fallback and zero-timeout quirk, and explicit treatment of real-time clock-step
monitoring/sysctl. Do not silently suppress cancellation or clock changes.
Crucially, ownership.c currently treats every shim descriptor as epoll; add a
real kind discriminator before adding timer descriptors to that registry.
Then wire read/count semantics, poll/epoll readiness, flags, close and NDK tests.
No physical PS4 test or Roblox startup/gameplay. Evidence: verification.json
native_kqueue_timer. Existing host tests are unchanged; this increment validates
the changed emulator path with native probes.

## Shared epoll exports and status flags (previous increment)

The shared Android libc provider now exports epoll_create/epoll_create1/epoll_ctl/
epoll_wait and routes guest close through the native shim plus managed eventfd
backend. All libc users link the bridge; the NDK epoll fixture no longer installs
private overrides (only its negative control replaces epoll_wait).

fcntl F_GETFL/F_SETFL uses refcounted, mutex-protected queue state: O_RDWR plus
O_APPEND/O_NONBLOCK, preserving FD_CLOEXEC as native descriptor state. O_DIRECT
fails EINVAL; supported ignored flags do not alter state. Other status flags
remain explicitly unsupported. Ordinary descriptor/stdio/metadata guards and
flush-before-lock handling apply through the shared providers.

The official private client now advances from epoll_create1 to timerfd_create,
observed in build/epoll-export-client-discovery.log before updating the diagnostic.
It still refuses relocation before constructors/JNI_OnLoad; no startup/gameplay.
Next implement timerfd against a real native timer/wakeup mechanism, with NDK
ABI/error/lifetime probes before export. epoll's concurrent close/reuse, multiple
waiters, nested queues, synthetic socket errors and resource failures remain
unverified limits, not guarantees inferred from relocation progress.
Evidence: verification.json android_epoll_shared_export. No physical PS4 proof.

## Epoll descriptor I/O boundaries (previous increment)

The bridge now queries the native shim's refcounted descriptor registry instead
of exposing the backing kqueue as an ordinary file. Only epoll descriptors are
built into that registry (eventfd remains in the separate runtime registry).
The shared descriptor providers reject read/write with EINVAL, positioned I/O
with ESPIPE, truncate/fsync with EINVAL, and provide the anonymous-inode seek
behavior. fdopen/fstat explicitly refuse ENOTSUP until their Android contracts
are implemented; they must not leak backing queue metadata or stdio behavior.

The weak ownership query defaults to false without the isolated bridge. The
strong bridge query preserves native errno and releases its descriptor reference.
NDK checks run through the actual shared descriptor/stdio/stat providers.
Production epoll exports are still absent; fcntl queue status and other fd-only
operations need integration before export. Concurrent close/reuse remains
unproven. Evidence: verification.json android_epoll_descriptor_boundaries.
No physical PS4, Roblox startup or gameplay proof.

## Blocking stream flush outside epoll locks (previous increment)

A new NDK two-thread regression fills a socket to EAGAIN, restores blocking
mode and closes its buffered FILE. The peer must create/close an epoll queue
before draining. The previous bridge deadlocks (host timeout at 15 seconds in
build/epoll-flush-host-before.log). The corrected bridge flushes before taking
shim ownership locks, purges pending buffers so libc cannot retry blocking I/O
inside the close callback, and preserves the first flush failure while still
closing/removing the descriptor. The SDK __fpurge implementation clears buffer
pointers; the SDK archive remains unchanged.

The caller must exclude concurrent use of a FILE being destroyed, as for fclose.
This test addresses the reproduced cross-thread epoll/flush lock cycle; it is
not proof of arbitrary concurrent queue destruction or fd reuse safety.
Production epoll exports are still absent and client refusal is epoll_create1.
Next: queue-fd operation ownership and central production provider integration.
Synthetic socket errors, simultaneous wait/ctl/close and nested queues remain
open. Evidence: verification.json android_epoll_flush_order. No physical PS4,
Roblox startup or gameplay proof.

## Watched stdio closure (previous increment)

The isolated epoll bridge now participates in the real stdio provider's fclose
path, after legacy FILE identity translation. A narrow close-callback patch is
applied to a build-local copy of pinned epoll-shim; the submodule stays pristine.
The callback runs exactly once after registration removal, under the existing
ownership locks. Ordinary close retains its eventfd backend and default path.

The NDK fixture verifies buffered socket output reaches its peer, EOF, closed-fd
errors, no stale readiness, exact fd-number reuse with a fresh registration, and
EAGAIN on a saturated nonblocking stream while still closing/forgetting it.
The test exposed the emulator's writev falling through to regular-file I/O for
sockets. It now uses actual host socket writev with translated errno.

Production epoll exports are still absent. Blocking fclose flushes currently
hold the shim ownership locks: audit lock ordering/backpressure and arrange
flush handling before production integration. Also remaining: queue-fd operation
ownership, synthetic socket errors, concurrent wait/ctl/close and nested queues.
No physical PS4 test, client startup or gameplay. See verification.json
android_epoll_stream_close for final evidence; prior increments are historical.
67 host tests, 20 repetitions and eight emulator reports meet expectations,
including the bad-payload negative control and unchanged client refusal.

## Isolated Android epoll bridge (previous increment)

New runtime/epoll_android.cpp translates Android create flags, packed 12-byte
records and native errors over the pinned kqueue adapter. epoll_probe loads an
NDK-built ELF through the real Bionic linker and overrides epoll/close only in
that probe. Production libc exports remain unchanged: client still stops at
epoll_create1 before constructors/JNI_OnLoad.

The native close hook removes managed eventfd registry state and closes its
backing descriptor through the shim. Explicit F_SETFD corrects libkqueue's
host default CLOEXEC. A failing native half-close/closed-fd check exposed the
missing OpenOrbis _fstat NID alias in the independent emulator; it now reaches
real fstat. The native pipe regression then exposed missing device metadata;
pipe/PTY descriptors now use host fstat and native stat translation as well.
No SDK changes or fabricated success implementation.

Fixture covers high-bit payloads/canaries, errors and errno isolation, levels,
edges, one-shot/rearm, socket half-close/RDHUP/EOF/full HUP, delayed eventfd wake,
drain, watched close and sequential reuse. Bad-data control must fail. See
verification.json android_epoll_candidate for final reports and hashes.
67 host tests and 20 repetitions pass. Seven final native reports meet their
expectations: two Android runs, payload negative control, native epoll, eventfd,
poll and client diagnostic. Client diagnostic PASS means the expected refusal,
not successful Roblox startup.

Next: integrate ownership with all production close paths (including fclose),
and audit queue fd operations, socket pending-error state, concurrent wait/ctl,
close/reuse races and nested queues before exporting epoll to the client.
No physical PS4 or Roblox startup/gameplay proof.

## Isolated native epoll candidate (previous increment)

Pinned MIT epoll-shim as ports/orbis/third_party/epoll-shim at
18159584bb3d17e601b9315a7398ace018251bdc. New epoll/ target builds its kqueue
adapter with prefixed exports, direct I/O, explicit signal-mask refusal and a
native mutex/condition RWLock. It is not registered in Android libc yet.
Native flags, errno and descriptor ownership still need an NDK bridge.

Found another host backend gap: libkqueue's public fd is a close-notification
pipe, not a pollable queue. The separate pinned libkqueue patch supplies a
pollable duplicate, used by host and emulator wrappers and closed after poll.
Build-libkqueue.sh now applies/verifies that exact patch. Its host suite passes.
Details/reproduction/limits: ports/orbis/epoll/README.md.

66 host tests, 20 candidate repetitions and eight native reports pass their
expectations: three candidate runs, edge-removal negative control, kqueue,
event_counter, gl and client. Four workers exercise 64 independent queue
lifecycles per candidate run. Native control needs a staged file, not getenv.
Evidence: verification.json native_epoll_candidate, build/epoll-*.

Client remains at epoll_create1. Next: NDK epoll fixture and Android ABI/error
translation, then central descriptor/eventfd ownership integration. Signal-mask
waits, socket EOF/error, multiple waiters, registration while blocked, nested
queues, close/reuse races and exhaustion remain unverified. SDK unchanged;
no physical PS4 or Roblox startup/gameplay proof.

## Native kqueue I/O backend (previous increment)

Local Linux emulator POSIX queues now use pinned libkqueue
46a3e130f88b0b0742575dcb01d77e336538024b (static archive; source stays in ignored
build/libkqueue-source). PS4 imports still target libkernel. Native queue devices
translate guest handles, opaque tokens, error receipts and host/native errno;
normal descriptor close removes watched registrations before closing host fds.
GPU/Sce queues keep their original backend. Reproduction and limits:
ports/orbis/emulator/KQUEUE.md and build-libkqueue.sh; licence included.

Expanded native probe passes three times: levels/partial drain, EV_CLEAR,
EV_ONESHOT, delayed-thread wake, disable/enable, receipts, sequential close/reuse,
USER and FD_CLOEXEC. Removing EV_CLEAR makes the control fail. gl/event_counter/
poll/client regressions also pass. Upstream libkqueue's host suite passes.
Evidence: verification.json native_kqueue_io and build/kqueue-io-*.

Correction: the old probe tried to switch existing registration flags using
EV_ADD. FreeBSD source preserves those flags. It now deletes/re-adds before the
edge test; subsequent two-transition checks remain. Initial failing run retained.

Client remains at epoll_create1. Next: integrate Android epoll over this backend
with descriptor ownership, 12-byte packed event ABI and exact error handling.
Concurrent close/reuse, nested queues, sockets EOF/error and registration during
blocked wait remain unverified. SDK unchanged. No physical PS4 or Roblox start.

## Epoll prerequisites (previous increment)

Client still stops at epoll_create1; no epoll success stubs were added. The new
native kqueue_backend_probe reproduces a real backend gap. SDK libkernel
kqueue/kevent imports previously reached emulator CommonStub (queue 0 and no
read event after write). Fixed the missing libkernel aliases. The real handler
also discarded unsupported read/write filters; it now fails ENOTSUP (45).
The native probe remains intentionally failing until I/O filters exist.

Two repeated failing native reports establish explicit refusal, not readiness.
GPU, finalizer and client regressions are checked separately. Current evidence:
verification.json native_kqueue_audit, build/kqueue-*. Previous successful
reports retain their historical emulator hashes. SDK is unchanged.

Audited MIT epoll-shim 18159584bb3d17e601b9315a7398ace018251bdc in ignored
build/epoll-shim-audit. Linux reference: 112 selected cases, 104 passed, four
skipped, four failed at error-precedence expectations. No adapter is linked.
See runtime/EPOLL.md for ABI, descriptor ownership and feature-detection risks.
Next: implement actual emulator kqueue read/write filters and make the unchanged
native probe pass; then integrate the Android epoll adapter. Later probe branches
are not yet exercised. No physical PS4 or Roblox startup/gameplay proof.

## Process exit (previous increment)

Shared libc now exports _exit through native libkernel and exit through native
libc. The existing guest finalizer registry participates in normal exit only.
NDK fixtures register live C++ destructors and native callbacks, start a blocked
worker and call _exit. Statuses 0, 37, 255, 293 and -1 are checked externally.
The normal-exit substitution runs both sets of callbacks and fails the immediate
exit expectation. Native _exit import is verified in finalizers_probe.elf.

65 host tests and 20 immediate-exit repetitions pass. Ten native reports include
five exit statuses, one negative control, finalizer/mutex regressions and client
twice. Reports/hashes: verification.json native_process_exit; build/exit-*.
The local emulator's kernel exit now really terminates without host destructors;
previously it opened a fatal dialog. Runner waits for actual process status for
immediate-exit cases. Xvfb group cleanup may still be needed after process exit;
that is not the source of the observed return code. SDK unchanged.

The official client now refuses epoll_create1 before constructors/JNI_OnLoad.
Next: implement genuine epoll registration/readiness semantics atop the native
readiness backend, with eventfd/looper integration and controls. Buffered stream
flush distinctions, calls from worker threads and physical PS4 remain untested.
No Roblox startup/gameplay proof yet.

## Case-insensitive byte strings (previous increment)

strcasecmp and strncasecmp now use Android's locale-independent ASCII folding
and unsigned-byte ordering. Both are imported by the official client. No host
locale or native errno is consulted. This is byte comparison, not Unicode case
folding; locale-suffixed functions are not newly provided.

64 host tests, 20 mutex repetitions and four native emulator reports pass
(mutex twice/client twice). The NDK fixture compares every pair of byte values,
prefixes, NULs, zero/limited/SIZE_MAX bounds and existing errno sentinels.
Case-sensitive substitution fails memory result 510. Exact reports/hashes:
verification.json native_casecmp and build/case-*. SDK/emulator unchanged.

The official client now refuses _exit before constructors/JNI_OnLoad. Next:
implement actual immediate process termination, with an isolated exit-status
probe that distinguishes it from exit/atexit processing. No physical PS4 or
Roblox startup/gameplay proof yet.

## nan payload constructor (previous increment)

The math provider now constructs Android-compatible binary64 quiet NaNs,
including hexadecimal payload truncation and sign, without native musl's
payload loss. Eleven exact patterns run through the NDK loader under four
rounding modes with unchanged MXCSR and guest/native errno sentinels.

64 host tests and 20 mutex repetitions pass. Ignoring payloads fails worker
result 281. Native emulator verification: mutex twice and client twice; see
verification.json native_nan and build/nan-*. SDK and emulator unchanged.
No console deployment or physical PS4 result.

The official client advances to missing strcasecmp before constructors and
JNI_OnLoad. Next: audit case-insensitive string comparison, implement its real
Android contract and rerun the client. Roblox startup/gameplay remain unverified.

## pthread_getschedparam (previous increment)

The provider now reads native thread attributes before mapping Linux output.
Host OTHER/FIFO/RR/BATCH/IDLE are returned directly. Orbis OTHER maps to Android
OTHER/static priority zero; FIFO/RR/unknown policies return ENOTSUP without output
writes because their priority-domain mapping remains unverified. Native default
FIFO/700 is measured and explicitly refused, not reported as Linux scheduling.
Null output/zero-thread errors and guest errno/output canaries are checked.

64 host tests, 20 scheduler repetitions and five native emulator reports pass:
scheduler twice, mutex, client twice. Linker wrapping proves ten native query
calls (five provider, five independent references), alongside 1,024 yields.
Bogus successful-query control fails result 13. Reports/hashes:
verification.json native_pthread_sched_query; logs: build/sched-query-*.
SDK/emulator unchanged; no live jobs or console deployment. No priorities were
changed. Native OTHER conversion, cross-thread queries and termination races are
not exercised here; emulator attributes do not prove scheduling enforcement.

The official client advances to missing nan before constructors/JNI_OnLoad.
Next: add the real native math NaN constructor with NDK ABI/classification,
payload and floating-environment checks appropriate to its contract, then rerun
the client. Physical PS4 execution and Roblox gameplay remain unverified.

## prctl task names (previous increment)

Production prctl implements SET_NAME/GET_NAME for the calling native thread.
Names truncate to 15 bytes; GET_NAME writes a zero-padded 16-byte result from a
bounded native buffer. Null pointers fail EFAULT. All other options fail EINVAL
without reading varargs or changing process state. This is not full Linux prctl
support; dumpability/security controls and SYS_prctl dispatch remain unsupported.

64 host tests, 20 process-control repetitions and five native emulator reports
pass: process_control twice, mutex, client twice. The NDK fixture checks names,
padding/canaries, pthread readback, errors, worker isolation and parent restoration.
No-op control fails line 24. Linux reference confirms padding/truncation. Reports
and exact hashes: verification.json native_prctl; logs: build/prctl-*. SDK and
emulator unchanged. No live test jobs or console deployment.

The official client now stops at pthread_getschedparam before constructors and
JNI_OnLoad. Next: audit actual scheduler query semantics and Android/native
policy/priority mapping. Do not certify emulator metadata as real scheduling
behavior; PROCESS_CONTROL.md records that previous scheduler setters lack a
real emulator backend. Physical PS4 and Roblox gameplay remain unverified.

## Thread signal masks (previous increment)

pthread_sigmask now translates Android operations and the existing common-signal
map to actual native thread masks. Positive pthread error codes do not set guest
errno. Null-input queries, aliased input/old output and uncatchable bits are tested.
Reserved/RT/excluded signals remain explicitly ENOTSUP. Preflight old-mask
representability is checked, but asynchronous native mask changes between query
and update remain unverified; see runtime/ANDROID_SIGNALS.md.

64 host tests and 20 signal repetitions pass. Five final native emulator runs
pass: signals twice, jump-mask restoration, actual client twice. The expanded
NDK fixture verifies inherited masks, child-only changes, pending parent delivery
and three callbacks, alongside all eight existing fault/context callbacks. No-op
mask control fails line 145. Reports/hashes: verification.json native_thread_masks;
logs: build/thread-mask-*. SDK/emulator unchanged. No running test jobs or console
deployment; no physical PS4 proof.

Both actual-client runs now stop at missing prctl before constructors/JNI_OnLoad.
Next: audit required prctl operations and implement real platform equivalents;
keep unsupported process controls explicit. Native realpath symlinks and counter
stdio/metadata still return unsupported errors. Roblox startup/gameplay remains
unverified and the overall port is incomplete.

## Guest realpath (previous increment)

Production realpath visits actual path components before dot folding, uses the
established guest working directory, supports caller/allocated output, and keeps
native errno isolated. Missing/non-directory traversal errors are preserved.
Host builds resolve symbolic links. Native SDK readlink returns ENOSYS, so Orbis
realpath explicitly refuses symbolic-link components; that remains a limitation.
See runtime/REALPATH.md for the precise tested scope and race/pointer limitations.

All 64 host tests and 20 realpath repetitions pass. Five final native emulator
runs pass: realpath twice, descriptors, client twice. Wrong-path control fails
line 11. Initial native runs exposed missing lstat virtual-root dot entries;
the independent emulator now reuses existing root stat metadata for those entries.
The cumulative GPL patch reverse-checks and its hash/binary hash are recorded.
SDK unchanged. Reports/hashes: verification.json native_realpath; logs:
build/realpath-*. No probe jobs remain running and no console deployment occurred.

Both official-client runs advance from realpath to missing pthread_sigmask before
constructors/JNI_OnLoad. Next: implement thread signal-mask translation with real
pending/delivery/thread isolation evidence, reusing the established signal map.
Counter stdio/metadata and native realpath symlinks remain explicitly unsupported.
Physical PS4 execution and Roblox gameplay remain unverified.

## Interface name lookup (previous increment)

Production if_nametoindex uses the actual host lookup or a native Orbis BSD
SIOCGIFINDEX request (0xc0206920, 32-byte record, 16-bit index at offset 16).
No guessed interface indices or name aliases. Null/empty/long/missing names have
explicit failures; temporary query socket is closed. SDK's Linux ioctl layout
is not forwarded. Physical kernel support remains INFERRED from PS4 payload SDK
and FreeBSD declarations, not verified on a console.

The independent emulator now dispatches/translates this BSD request to actual
host lookup. The runner stages a separate host-enumerated name/index list; the
NDK probe compares all four current interfaces and checks descriptor counts.
63 host tests, 20 repetitions, six final emulator reports pass: inet twice,
ioctl, sockets, client twice. Wrong-index control fails line 38. The first native
run run-ve24jeq9 found a missing emulator dispatch branch; fixed final reports
are under native_interface_lookup in verification.json. Logs build/interfaces-*.
SDK is unchanged; emulator and cumulative GPL patch have new recorded hashes.
Patch reverse-check succeeds. No running test jobs or console deployment.

The real client advances to missing realpath before constructors/JNI_OnLoad.
Next: implement guest-path-aware realpath without bypassing the virtual path
contract, verify real files/symlinks/errors, then rerun the official client.
Counter metadata/stdio remain explicitly ENOTSUP; physical PS4 and gameplay
remain unverified.

## Production eventfd export (previous increment)

The shared libc provider now exports eventfd. Both final native actual-client
runs advance past it and refuse if_nametoindex before constructors/JNI_OnLoad.
This is not startup/gameplay; Roblox has not executed the counter implementation.
The NDK fixture obtains eventfd from production libc and proves its runtime path.

Counter fdopen/fstat/fchmod/fchown explicitly return ENOTSUP until full stream and
inode semantics are implemented. This replaces the earlier prerequisite of full
metadata/stdio support with a tested unsupported boundary; those capabilities
remain outstanding, not completed. Failed fdopen retains the caller's descriptor
and value; failed fstat leaves output untouched. Ordinary files keep existing
behavior. The SDK cookie stdio read path can split reads at len-1, so a raw
fopencookie wrapper is not sufficient for eight-byte counter semantics.

Verified: 63 host tests, 20 counter repetitions, six native emulator runs (counter
twice, descriptors, stdio, client twice). Raw-fdopen negative control fails at
line 189. Positive counter descriptor counts match. Exact current hashes and
reports: verification.json event_counter_export; logs: build/event-export-*.log.
The discovery run run-94ejnrjp intentionally failed the old eventfd diagnostic
expectation and established the new if_nametoindex blocker. SDK/emulator unchanged.
No running probe jobs, no console delivery, no physical PS4 proof.

Next: implement native if_nametoindex from real network interface evidence. SDK
net/if.h declares it; audit its libc implementation before assuming Orbis support.
Net.h also declares sceNetGetIfList; verify ABI/backend behavior rather than invent
interface indices. Counter stdio/metadata, signal safety, close/reuse races and
resource-exhaustion remain tracked limitations.

## Event counter file operations and Android looper (previous increment)

Managed lseek returns zero for whence 0..4, as measured on Linux eventfd.
Valid-offset pread/pwrite return ESPIPE; fsync/ftruncate return EINVAL. They no
longer operate on the backing socket. The NDK fixture now loads libandroid and
verifies counter input wake from a delayed writer, output readiness suppression
at saturation/restoration after draining, and callback read/self-removal. The
looper runs on a guest thread so its wake pipes are released before FD readback.

All 63 host tests, 20 repetitions and five native emulator reports pass: counter
twice, descriptors, looper and actual-client diagnostic. Positive counter FD counts
match before/after. Raw lseek control fails at line 163; hidden looper output
control fails at line 147. Linux file-operation reference retains counter value.
Reports/hashes: verification.json event_counter_looper. Logs and reference:
build/event-looper-*. SDK/emulator unchanged, no running test jobs.
The real client still refuses eventfd before constructors/JNI_OnLoad; no physical
PS4 validation or console deployment occurred.

Next: metadata and stdio ownership before production eventfd export. Close/reuse,
async-signal safety and resource-exhaustion remain unverified. Earlier reports
refer to their recorded historical artifacts, not these relinked binaries.

## Event counter socket/ioctl ownership (previous increment)

Counter descriptors are now rejected by socket-only operations, including
message batches. Counter ioctl handles NONBLOCK virtually, preserves APPEND,
changes public CLOEXEC, and rejects FIONREAD/terminal requests with ENOTTY.
No socket transport bytes are exposed through those paths. The same ownership
fixture passes against Linux eventfd. Raw getsockopt negative control fails at
line 103, detecting backing socket type exposure.

All 63 host tests, 20 counter repetitions and six native emulator runs pass:
counter twice, sockets, messages, ioctl and actual-client diagnostic. Counter
positive runs retain descriptor counts before/after. The actual client still
refuses eventfd before constructors/JNI_OnLoad. No console deployment or physical
PS4 proof. Exact current hashes/reports: verification.json event_counter_ownership;
logs: build/event-ownership-*.log. Earlier reports retain their historical hashes.
SDK/emulator unchanged; no test jobs remain running.

Next: metadata/file-operation ownership and stdio cookie integration, then Android
looper behavior, before exporting eventfd to the client. Close/reuse races,
async-signal safety and resource-exhaustion paths remain unverified.

## Event counter central I/O (previous increment)

Central libc read/write/close/fcntl now handle managed counters, and fortified
read/write aliases follow the same path. The probe only registers eventfd itself.
All 63 host tests and 20 counter repetitions pass. Two native counter runs,
the native descriptors probe and the actual-client diagnostic pass in isolated
shadPS4. Positive counter descriptor counts match before/after. Bypassing managed
__read_chk with native read fails at line 67 after eight flag cases, as expected.
The actual client still refuses eventfd before constructors/JNI_OnLoad.

Evidence: build/event-central-host-{tests,repeat,positive,negative}.log and
build/event-central-native-{event_counter_probe,event_counter_probe-repeat,
descriptors_probe,client_probe}.log. Exact current hashes and report paths are in
verification.json under event_counter_central_io. Shared-provider relinking changed
40 artifacts; earlier reports refer to earlier hashes and are historical.
SDK and emulator are unchanged. No physical PS4 test or deployment occurred.
Socket-only, metadata, ioctl, stdio ownership and Android looper integration remain
prerequisites before production eventfd export. No probe jobs remain running.

## Event counter foundation (verified isolated increment)

An isolated event_counter module implements a real 64-bit counter, semaphore,
nonblocking/blocked I/O and actual poll/select readiness using a local socket
pair. Central descriptor providers now own read/write/close/fcntl dispatch,
including fortified read/write aliases. Only event_counter_probe installs the
eventfd creation symbol; production libc does not export it yet and the actual
client remains blocked there.

In the earlier foundation increment, all 63 host tests and 20 repetitions passed.
Two final native runs passed eight flag
combinations, aggregation, saturation, blocked reads/writes, status/descriptor
flags, null-read ordering and native poll/select readiness. A semaphore-ignored
control fails at line 36 after one normal case. Positive host/native descriptor
counts in range 0..1023 match before/after. Exact hashes and cleanup were checked
under event_counter_foundation in verification.json; final runs completed.
Logs: build/event-counter-native-final.log and build/event-counter-native-repeat.log.
SDK/emulator and all pre-existing native artifact hashes remain unchanged.

Next at that point: audit metadata,
ioctl, socket-only and stdio operations to avoid exposing transport bytes or socket
metadata; verify Android looper use and failure/close behavior. Async-signal safety,
close/reuse races and allocation/exhaustion injection remain outstanding. See
ports/orbis/runtime/EVENT_COUNTER.md. Physical PS4 and gameplay remain unverified.

## Select (verified increment)

select now uses native readiness and explicit Android bitmaps/timeval records,
with independent wake pipes for deferred message errors. The independent emulator
maps actual pipes/files/sockets, waits with no descriptors, clears timeout results
and counts guest bits across sets. OOB flag translation was added after the urgent
TCP test exposed its absence. The SDK archive remains unchanged.

All 62 host tests and 40 poll/message repetitions pass. A zero-select control
fails writable readiness at line 64. Two native poll/select runs, two message
runs, sockets and client all pass; exact artifact hashes and cleanup were checked
under native_select in verification.json. Final driver completed; evidence:
build/select-final-progress.log. This includes regular files, urgent data,
remaining/no-fd timeouts, delayed wake, 65535-bit-range buffers and an already
pending receive error with no packet left. Late deferred-error injection during
blocked select, select EINTR timing and concurrent close/reuse remain unverified.

The client now refuses eventfd before constructors/JNI_OnLoad. Physical PS4,
startup and gameplay remain unverified. See ports/orbis/runtime/SELECT.md.
Next: inspect eventfd requirements and native primitives; do not alias it to an
ordinary pipe without implementing its counter, semaphore, flags and readiness.

## Checked descriptor sets (verified increment)

__FD_SET_chk, __FD_CLR_chk and __FD_ISSET_chk explicitly handle Android's
1024-bit record. All positions are checked against raw bytes, including clear,
repeat/idempotent operations, canaries and errno. All 62 host tests and 20 poll
repetitions pass. Nine host invalid range/capacity cases terminate with SIGABRT;
a no-op SET control fails first readback. Two native fdset/poll runs and the client
diagnostic pass with exact artifact hashes and cleanup verified in verification.json
under native_fdsets. Final runs completed; build/fdset-final-progress.log.

At this milestone the client refused select before constructors/JNI_OnLoad. These bit operations
do not implement readiness/select. SDK/emulator unchanged; new fatal paths are
host-tested only. Physical PS4 and startup/gameplay remain unverified.
See ports/orbis/runtime/FDSETS.md. Next: select, checking timeout ABI, descriptor
error behavior, bit counts across read/write/exception sets and existing poll's
pending-message wake handling. Do not assume native SDK select is implemented.

## Accept4 (verified increment)

accept4 now shares accept's native path with explicit Android NONBLOCK/CLOEXEC
translation. All four flag combinations pass real IPv4/IPv6 readback/data tests.
All 62 host tests and 20 socket repetitions pass. The final ignored-flags control
fails actual nonblocking readback (line 142), preserving native errno.
Two final native socket runs and the client diagnostic pass with exact hashes
and cleanup reconciled under native_accept4 in verification.json. Evidence:
build/accept4-final-progress.log. Final runs completed; SDK/emulator unchanged.
At this milestone the client refused __FD_SET_chk before constructors/JNI_OnLoad.
The fcntl fallback does not provide atomic flags versus concurrent fork/exec;
partial setup failure is not injected in this increment. Physical PS4 and
Roblox startup/gameplay remain unverified. See ports/orbis/runtime/ACCEPT4.md.
Next: the three checked FD_SET/CLR/ISSET imports. NDK sys/select.h declares
1024 bits, with fd_mask words (unsigned long on x86-64). Verify Bionic's complete
size/range contract before implementation, then exercise real NDK bit operations.

## Fortified sendto (verified increment)

__sendto_chk uses the existing socket adapter after checking buffer capacity.
The expanded NDK socket fixture passes host/native for IPv4/IPv6 real packet
readback, connected/addressed sockets, zero-length packets and errors. All 62
host tests and 20 socket repetitions pass. A host overflow child terminates with
SIGABRT; a no-op sender control fails actual receive at line 66.
Two final native socket runs and the actual client diagnostic pass; hashes and
cleanup verified under native_checked_send in verification.json. Evidence:
build/sendchk-final-progress.log. Final runs are complete; SDK/emulator unchanged.
At this milestone the client next refused accept4, before constructors/JNI_OnLoad. No native fatal,
physical console or gameplay proof. See ports/orbis/runtime/CHECKED_SEND.md.
Next-step notes: build/accept4-next.md. Plain accept already exists; accept4 does
not yet exist despite an earlier mistaken sentence in SOCKETS.md, now corrected.

## Fortified descriptors (verified increment)

__open_2, __read_chk, __write_chk and __readlink_chk are integrated with existing
file adapters. The real NDK descriptor fixture verifies contents, read-only writes,
CLOEXEC, directory opens, exact buffer capacities and bounded link text.
All 62 host tests and 20 descriptor repetitions pass. Ten host fatal cases cover
missing mode, buffer bounds and SSIZE_MAX. A writable-open negative control fails
actual write readback at line 93. Native descriptor execution and its repeat pass,
including 20 lock readbacks each, with exact executed hashes and cleanup verified.
At this milestone the client stopped at __sendto_chk before constructors/JNI_OnLoad.

Evidence: verification.json native_fortified_descriptors and
build/open2-final-progress.log. Final runs completed; SDK/emulator unchanged.
Fatal termination for these new entries is host-tested only. Physical PS4 and
Roblox startup/gameplay remain unverified. See ports/orbis/runtime/OPEN2.md.
Next: __sendto_chk; AOSP fortify.cpp locally audited in build/aosp-fortify-reference.cpp.
Its argument order is fd, buffer, count, capacity, flags, address, address length;
it checks capacity before existing sendto (no separate SSIZE_MAX fatal check).

## File timestamps (verified increment)

utime and utimes now apply real timestamps using sceKernelUtimes. The SDK libc
utime/utimensat route is an ENOSYS stub, so it is not used. The independent
emulator implements the exported kernel operation on writable host-backed paths.
The expanded NDK fixture passes host/native, including post-2038/negative seconds,
microseconds, current time and readback through stat/fstat. All 62 host tests
and 20 repetitions pass. Independent no-op controls fail both timestamp APIs.
At this milestone the client stopped at __open_2 before constructors/JNI_OnLoad.

Final serial driver completed: file times twice, client, stdio, directories and
descriptors all pass, including 20 descriptor-lock readbacks. Exact executed
hashes and cleanup were reconciled under native_file_times in verification.json.
Evidence: build/file-times-final-progress.log. SDK archive unchanged; physical
PS4 and gameplay remain unverified. See ports/orbis/runtime/FILE_TIMES.md.
Next: __open_2; local audit notes in build/open2-next.md.

## IP address conversions (verified increment)

inet_pton/inet_ntop now map Android IPv4/IPv6 to the native SDK families.
The NDK fixture passes on host and native shadPS4; all 61 host tests and 20 inet
repetitions pass. A wrong-family control fails at the first IPv6 address.
At this milestone the client progressed to utime, before constructors/JNI_OnLoad.
Final native inet/repeat/client runs completed successfully; exact hashes and
cleanup are checked in verification.json under native_inet. Logs are in
build/inet-final-progress.log. The previous 51-probe native suite is retained
for unchanged artifacts; this increment ran targeted native tests and the full
host suite. Next: file timestamp ABI and utime.
See ports/orbis/runtime/INET.md. Physical PS4 and gameplay remain unverified.

## Native socketpairs (verified increment)

The socketpair provider is registered. At this milestone the client stopped at inet_pton,
before constructors/JNI_OnLoad. Real native AF_UNIX stream/datagram/seqpacket/RAW
alias tests pass, including flags, half-close, messages, names, empty source
addresses, buffer options and timestamp ancillary data. Direct native protocol
and type errors read back 43/44 with untouched descriptor outputs.

Corrections: adopted UnixSocket descriptors now retain real socket type; options
query real state; Unix/IP share flag, message-layout and network-error translation.
The new recvfrom source-address check exposed a host adapter bug (line 41 before
fix), and direct native error checks exposed Linux93 leaking through the generic
kernel errno helper. Both were corrected and the expanded fixture passes.

All 60 host tests and 60 socketpair/IP/message repetitions pass. Host partial flag
failure closes both descriptors; the ignored-flag control fails line 18/cases1.
The native removed-peek control fails content readback line 36/cases0. Production
source/executable were restored before final regression. The original SDK and
emulator remain untouched.

All 51 native probes and three pair/socket/message repeats pass. Final reports
verify executed artifact hashes, control failures, cleanup, 20 descriptor-lock
readbacks and graphics mode 2. Evidence is in verification.json under
native_socketpairs and build/socketpairs-final-progress.log. The final driver
has completed; inspect current processes before starting another emulator run.

Next: inet_pton/inet_ntop. Local SDK objects test native AF_INET6=28, so explicit
Android10-to-native mapping is required. See build/inet-next.md. This audit is
not execution proof. No physical PS4, constructors, JNI_OnLoad or gameplay proof.

## Native terminal integration (verified increment)

Native PTY and Android function/ioctl tests pass. At this earlier milestone the client stopped at
socketpair, before constructors/JNI_OnLoad. The independent emulator opens real
PTY masters and scoped slave paths, translates BSD records through host libc,
and uses real read/write/poll/fcntl. The Android provider and TCGETS/TCSETS/W/F
are registered. The SDK archive and original emulator are unchanged.

All 59 host tests and 20 terminal repetitions pass. Host zero-get/ignored-set
controls fail at NDK line30, with errno isolated. The native ignored-set emulator
fails the identical final fixture there too. The first native attempt failed
because kernel ioctl dispatch had not yet been extended; it was fixed before
acceptance, and its failed report is retained.

The full 50-probe native suite and terminal/ioctl repeats pass. The final
reconciler verified every executed eboot/guest hash, one native/two host controls,
20/20 descriptor lock readbacks and graphics readbacks mode2. The ledger and
negative report were independently reparsed. Evidence: verification.json under
native_terminals and build/terminals-final-progress.log. The normal emulator
source and executable were restored after building the saved control. All test
processes have completed and their reports record cleanup. No deployment was made.

Next actual work is socketpair; read-only source/import findings are in
build/terminal-next-socketpair.md. libkernel.so exports it; the Linux emulator
uses real AF_UNIX pairs but its failure errno mapping and UnixSocket option/packet paths need examination. No
physical PS4 proof, client constructors or gameplay yet.

## Android signal actions (verified increment)

The client now resolves sigaction and signal and actually stops at tcgetattr,
before constructors/JNI_OnLoad. Nine Android signal exports are registered in
client_probe; see ports/orbis/runtime/ANDROID_SIGNALS.md for exact support.
The adapter has separate Android layouts, number/flag/mask conversion, logical
queries, native-to-Android callback/context conversion and actual return-state
writeback. Unsupported masks/restorers fail explicitly; pthread_sigmask and
sigprocmask remain unexported. Never equate sigfillset's 64-bit result with
support for every action-mask bit.

The real NDK guest verifies USR/BUS delivery, pending action masks, errno on two
prepared threads, signal/raise/ignore/reset, zero-signal checks, nonlocal returns
out of and inside handlers, and eight own ILL/SEGV faults with GPR/PC/FP/mask
writeback on normal/alternate stacks. Native private errno state avoids the
shared guest-key registry lock; thread entry prepares it before Android code.
The existing 88-byte jump format now saves callback depth in mask metadata.
Immutable logical records and last-callable records are retained separately so
switching to DFL/IGN does not clear a previously selected callback. Full
registration/delivery atomicity remains unverified.

A source audit caught an incorrect initial raise(0) assumption and the emulator's
zero rejection/dropped pthread_kill errors. The Linux backend now performs the
real zero check and preserves positive errors/errno. The pre-zero saved emulator
fails the final native mask fixture. A rebuilt saved no-copyback emulator fails
the final NDK fault readback; host success-only/context-discard controls also fail.
The earlier interrupted pre-zero suite remains under build/signals-prezero-*.

All 58 host tests and 60 signal/jump/native-mask repetitions pass. The full 49
native suite and three repeats passed. Final signals/client reruns cover the
record/restorer/mask/alignment refinements; signals was run twice again after
making the shared NDK thread-fixture write atomic. Both host controls and both
native controls fail at the intended checks. The reconciler checked exact
executed hashes, all 49 reports, three repeats, descriptor readbacks and graphics
mode 2. See build/signals-atomic-progress.log and verification.json. No test
process remains active. The SDK archive and original emulator are unchanged.
Rust source remains unchanged (prior 1885 passing tests, 38 ignored).

Next: continue from observed tcgetattr. Terminal
records need ABI/error checks; do not fabricate a TTY for normal file/socket
handles. Initial local audit: the SDK has tcgetattr/tcsetattr exports calling
ioctl, but its termios header is Linux-shaped. The independent emulator ioctl
adapter currently handles FIONREAD/FIONBIO/FIOCLEX/FIONCLEX only, with ENOTTY
for other commands. A direct libc passthrough is therefore not terminal proof.
Use an API28-or-newer NDK fixture: earlier termios wrappers are static inlines. Also complete reserved/RT mask conversion for the later pthread_sigmask
import. The pinned AOSP signal audit is in build/android-signal-audit.json,
with raise.cpp separately saved. No login/gameplay or physical PS4 proof yet.

## Native fault contexts (previous verified increment)

The independent Linux emulator now dispatches POSIX fault callbacks after Core
HLE handlers decline, retaining Core's native handler. Guest masks/NODEFER and
software RESETHAND are applied separately; only RESTART adjusts Core's kernel
flags. A stack trampoline preserves Core's frame and the interrupted red zone
when a guest callback requests the normal stack. Legacy FXSAVE payload copyback
preserves Linux extended-state metadata. See ports/orbis/runtime/FAULTS.md for
explicit scope and unverified corners; Android sigaction is still not exported.

New signal_fault_probe recovers from its own UD2 and read from address 1. Ten
faults cover normal/alternate stacks, NODEFER, reset and reinstallation. It checks
input signal/context, actual GPR/PC/XMM0/MXCSR/mask writeback, red-zone sentinels
and stack canaries. Host and native focused checks pass. Saved pre-context
emulator refuses fault registration; saved without-fault-writeback reaches the
handler but fails actual RAX/FP readback with the identical final fixture.

All 57 host tests and 60 signal/action/fault repetitions pass. All 48 native
probes and fault/action repeats pass. Rust source is unchanged; retain its prior
verified results. The initial report reconciler reused its output-path variable
and overwrote the writeback-negative results.json (not guest logs or the ledger).
That malformed report is preserved; see build/fault-verifier-recovery.txt. The
fixed reconciler uses fault-writeback-negative-rerun.log for that fresh control.
It reconciled all 48 reports, two repeats, two controls, executed hashes, 20/20
descriptor readbacks and graphics mode 2. The ledger and both control reports
were then independently reparsed. No regression job remains. Originals remain
unchanged.

Next: implement the Android signal adapter and
real NDK fixture. Current client imports sigaction, signal, sigfillset,
pthread_sigmask, raise, sigaltstack and sigemptyset. Inspect Bionic reserved RT
signals before mask conversion; raw Orbis/emulator RT mapping remains unverified.
Pinned AOSP audit and precise next-step notes: build/android-signal-next.md and
build/android-signal-audit.json (source revision 731631f300090436d7f5df80d50b6275c8c60a93).
No constructors, JNI_OnLoad, gameplay or physical PS4 result yet.

## Native alternate stacks (previous verified increment)

The independent Linux sigaltstack path now preserves the exact allocation size,
replaces output flags and leaves output untouched on errors. It no longer logs
from the handler-accessible path. signal_action_probe adds dirty-output queries,
invalid flags, one-byte rejection, exact 8192-byte install/query (no delivery),
128 KiB on-stack delivery, in-handler EPERM, 4 KiB boundary canaries, disable and
original-stack restoration. Both host and native focused checks pass; the saved
shadps4-before-altstack fails the identical final fixture at query line 134.

All 56 host tests and 20 action repetitions pass. All 47 native probes and the
action repeat pass with the new emulator. build/update-altstack-verification.py
reconciled exact executed hashes, the saved-emulator negative control, 20/20
descriptor readbacks and graphics mode 2. No regression process remains.
No production Android signal exports were added; client still stops at sigaction.
Rust source is unchanged and its previous verified results are retained.

Next: use build/signal-fault-reference.cpp as the Linux-only reference for a native fault
fixture. Its own UD2 verifies siginfo, GPR/PC/XMM0/MXCSR/mask writeback; 20 runs
pass and separate omitted FP/GPR-writeback controls fail. Those are Linux host
results, not native Orbis or physical PS4 evidence. API21 NDK r30 versus glibc
layout measurements are in build/signal-context-layout-results.txt and the
tracked runtime/SIGNALS.md ABI table. Logs are in
build/signal-fault-reference-results.log. Core HLE dispatch must remain first;
software RESETHAND and stack selection must not disable Core's fault handlers.

## Native signal actions and mask ABI (previous verified increment)

Android sigaction is still unresolved. New signal_action_probe exposes the old
emulator query mutation and Linux SA_RESTORER leakage using raw Orbis records.
The independent Linux backend now passes actual thread-directed delivery,
replacement, old-handler queries, masks, NODEFER, reset, SIGINFO pid/code and
blocking-read EINTR versus RESTART. Fault SEGV/BUS/ILL/context/FP/alternate stack
and the SCE two-argument exception API remain unsupported or unverified; Core
fault dispatch is preserved. See ports/orbis/runtime/SIGNALS.md for exact scope.

Production fix: native_signals.h gives BSD mask operations 1/2/3 and USR1/2=30/31.
The old SDK macros were Linux values, and the emulator matched that mistake.
Jump save/restore and native fixtures now use raw values; cordial_jump's Orbis
compile definition was also missing. The corrected emulator exposed jump case
32 until that definition was added. pthread_sigmask now returns positive errors
without changing errno; sigprocmask no longer returns stubbed success.

The original emulator is unchanged; saved build/emulator-fd-build/
shadps4-before-signal-actions is the negative baseline. The ignored source adds
kernel/threads/signal_actions.inc (intent-to-add so the cumulative GPL patch
includes it). Patch reverse-check passes. Published handler records remain
immutable and retained until emulator shutdown; no concurrency/FP/context claim.

All 56 host tests and 60 signal/action/jump repetitions pass; Cargo release and
1885 Rust tests pass (38 ignored). All 47 final native probes and three repeats
pass; both saved-emulator negative controls fail as expected with identical
final guest artifacts. build/update-signal-actions-verification.py reconciles
executed hashes, all reports, 20 descriptor readbacks and graphics mode 2.
The regression completed; no emulator test remains running.

Next: implement fault-context chaining and prove guest-owned register writeback before adding
the Android sigaction adapter. build/signal-context-audit.md records the next
fixture design and conflicting public context layouts. NDK sigaction flags/handler/mask/restorer offsets
are 0/8/16/24; raw Orbis handler/flags/mask offsets are 0/8/12. Android and Orbis
siginfo/ucontext are different; SDK's musl ucontext must not be used as raw Orbis.

GitHub Actions currently refuses hosted jobs before execution; those failures
are distinct from local test results. Inspect run 40275251134/40275251124 for
the account-side annotation. No workflow settings were changed.

## Formatted input (previous increment)

sscanf/vsscanf/fscanf/vfscanf/scanf/vscanf now validate and copy the full format
before any input or assignments, then use native scanning with va_copy. Scalar
sizes, legacy D/O/q, scansets, suppression, %n, input exhaustion and partial
matching are covered. Android binary128, wide/locale/allocation/positional and
newer b/w formats remain explicitly unsupported. See runtime/SCANNING.md.

Both NDK API21 and API26 fixtures pass in the emulator. They cover mutable stdin
and legacy __sF routing using real native stdin pushback and files, not console
input. Initial native freopen setup failed (SDK __dup3); no freopen export was
added. SDK mismatch EINVAL is suppressed only for ordinary matching failure;
write-only stream error flags/EBADF are reconciled for SDK and glibc differences.
The native __toread public SDK object audit is in build/sdk-scan-toread.lo;
AOSP source audits are build/android-vfscanf.cpp and build/android-refill.c.

All 55 host tests and 20 scan repetitions pass. The raw-binary128 control fails
at guest line 50. All seven affected/new native probes and the scan repeat pass;
39 reports are retained only for byte-identical artifacts and identical emulator.
build/update-scan-verification.py reconciles all 46 current probe reports and
executed artifact hashes, including 20/20 descriptor lock readbacks. Cargo release
and 1885 Rust tests pass (38 ignored); logs are build/scan-cargo-*.log. No build
or emulator job remains. The SDK archive and emulator binary are unchanged.
The next actual client refusal is sigaction; no constructors or JNI_OnLoad run.

Next: audit Android/native signal
numbers, sigaction layouts, handlers, masks and flag semantics. Existing native
signal-mask and sigsetjmp probes do not implement Android sigaction. Preserve
fatal signal diagnostics and do not install success-returning handler stubs.

## Socket messages (previous increment)

sendmsg/recvmsg/sendmmsg/recvmmsg now translate Android and raw Orbis records,
including real IPv4/IPv6 scatter/gather, timestamp controls, partial batches,
bounded monotonic timeouts and WAITFORONE. Deferred errors are consumed through
receive/read/SO_ERROR and wake every matching poll waiter using per-waiter pipes.
An initial regression exposed pipe descriptor reuse hiding POLLNVAL; the adapter
now snapshots invalid descriptors before allocating its pipe.
See [MESSAGES.md](ports/orbis/runtime/MESSAGES.md) for explicit limits.

All 54 host tests pass; 20 message and 20 poll repetitions pass. Disabling wake
notifications fails the waiting-thread assertion; fake sends fail the bounded
readability assertion. The two-waiter final fixture is included in these checks.
All 45 final native probes and message/poll/auxiliary repeats pass. The saved
pre-message emulator fails at guest line 123 with identical final artifacts.
build/update-messages-verification.py verifies every report and executed hash,
20/20 locked-memory readbacks, mode-2 GL/EGL/window readbacks, distinct auxiliary
fingerprints and the unchanged SDK. Cargo release and 1885 Rust tests pass
(38 ignored). No emulator jobs remain. The final runner originally asserted a
positive observation for the intentional negative; its bookkeeping is corrected
and the separate verifier accepts only the recorded guest failure and cleanup.
Native client discovery observed missing sscanf; the final client probe expects
that exact refusal. No constructors, JNI_OnLoad or gameplay has run.

The independent emulator includes raw libkernel bindings, signed sendmsg returns,
real Orbis/Linux message and timestamp conversion, and ENOTSOCK distinction.
The cumulative GPL patch reverse-applies cleanly; SDK libc.a remains unchanged.
Current physical ancillary layout is INFERRED from FreeBSD 9, not console-tested.
Historical next step, now implemented above: see build/scanf-audit.md and
build/android-vfscanf.cpp (public AOSP source), then implement bounded scanf-family
format parsing with explicit rejection of Android binary128 and unimplemented
wide/locale conversions, preserving assignment counts and untouched outputs.

## Auxiliary values and ancillary traversal (previous increment)

getauxval now returns owned x86-64 metadata: the 16 KiB guest page contract,
native UID/EUID, a stable platform string, an explicitly supported CPUID
instruction mask, no Linux HWCAP2 extensions, and 16 persistent random bytes
from sceRandomGetRandomNumber/getentropy. Missing metadata returns zero with
Android ENOENT; present zero values preserve errno. Native errno is isolated.
Do not interpret this as a complete Linux kernel auxv. See runtime/AUXILIARY.md.

The NDK fixture checks lifetime, identity, supported/absent entries and thread
errno. The native harness executes x87/SSE2/MMX/FXSR/CMOV/CMPXCHG8B and conditional
RDTSC/CLFLUSH. Two independent process fingerprints detect constant random data;
this is not entropy-quality proof. Host zero-only, wrong-page and fixed-random
controls are retained. No raw random material is logged.

The next observed import was __cmsg_nxthdr. It is now implemented with explicit
Android msghdr/cmsghdr layout, 8-byte alignment and checked arithmetic. The socket
fixture verifies offsets, short/exact tails, zero length, overflow, unchanged
storage and errno. Its always-null negative control fails line 140. This does
not implement message I/O; client relocation now stops at recvmmsg.

The first full regression found identical random fingerprints across separate
emulator starts: its sceRandomGetRandomNumber used unseeded std::rand(). The
independent Linux patch now uses real host getrandom with short-read/EINTR
handling and fatal failure, not predictable output. Other host platforms are
explicitly unsupported by this validation patch. The final native fixture also
checks 64-byte canaries, 65-byte rejection without writes and zero-length success.
Saved shadps4-before-native-entropy repeats the same fingerprint with identical
final artifacts even though per-process tests pass. Initial pre-fix reports are
retained in build/auxiliary-before-entropy-*.log as diagnostics, not acceptance.

Final verification: all 44 native probes and auxiliary/socket repeats pass.
Two saved-emulator controls repeat fingerprint cb087eda with identical final
eboot/guest artifacts. The new emulator gives distinct fingerprints 863844cc and
0ef792b4; this detects the old constant source, not entropy quality. All 53 host
tests and 20 auxiliary plus 20 socket repetitions pass; Cargo release and 1885
Rust tests pass (38 ignored). build/auxiliary-final-progress.log and
build/update-auxiliary-verification.py reconcile all final reports, binary hashes
and the unchanged SDK. Descriptor readbacks remain 20/20; GL/EGL/window GPU
readbacks remain mode 2. No old reports are substituted for the 44 current probes.
No emulator jobs remain; physical PS4 is untested.
No client start, constructors, JNI_OnLoad or physical PS4 result is established.

Historical next step, now implemented by the message increment above:
audit recvmsg/sendmsg and batched recvmmsg/sendmmsg together. All four are
actual client imports, alongside socketpair/select/epoll. No relevant runtime
trace was found. Public emulator network sources include sys_net.cpp,
posix_sockets.cpp and unix_sockets.cpp; kernel.cpp registers sys_sendmsg under
libScePosix, and existing casts/32-bit lengths need auditing. Preserve Android
56-byte msghdr and 64-byte mmsghdr layout, iovec bounds, address/control conversion,
partial batch counts, timeout and MSG_WAITFORONE semantics. Do not forward BSD
control headers or silently discard requested controls.

ABI finding recorded before the message increment: SDK sys/socket.h uses a 56-byte padded musl
msghdr (flags at 48), but the public OrbisNetMsghdr in orbis/_types/net.h and
shadPS4 is 48 bytes (flags at 44). SDK recvmsg.lo/sendmsg.lo contain no code;
libkernel exports the raw functions, so no SDK translation is established.
Emulator PosixSocket::SendMessage/ReceiveMessage currently reinterpret-cast the
48-byte Orbis structure to Linux's 56-byte msghdr. This must be corrected, not
copied into the adapter. Raw recvmsg NID hI7oVeOluPM returns s64; sendmsg NID
aNeavPDNKzA currently returns int in sys_net.cpp (signed-return audit needed).
Native ancillary-header layout remains to be established; several SDK socket
constants are Linux leftovers and must not be assumed to describe Orbis.
Public-object inspection is retained in build/sdk-recvmsg.lo/sdk-sendmsg.lo.

## Directory streams (previous increment)

opendir/readdir/closedir now own native directory descriptors and translate raw
BSD records into Android x86-64 dirent records. Buffers/results/mutexes are per
stream. Bounds, native errno translation, EINTR retry and unchanged guest errno
at EOF are covered. Orbis d_off is an opaque ordinal; no directory seeking API
is exported. See ports/orbis/runtime/DIRECTORIES.md for scope and limits.

The NDK fixture enumerates 406 entries through multiple refills, checks every
inode/type against lstat, includes valid/dangling symlinks and a 255-byte name,
and interleaves independent streams. Separate threads enumerate concurrently.
Host-only controls check descriptor ownership/CLOEXEC/closure, malformed backend
records, overlarge read counts, EACCES and EINTR. A false-EOF provider fails.

The independent Linux emulator had synthetic directory inode/type information,
excluded dangling links and capped complete paths at 255 bytes. The patch uses
real host lstat metadata, includes dangling links and admits paths below 4096
bytes in common resolution/lstat. Other filesystem calls retain their old path
limits. It also owns the stored path and guards empty record buffers. PFS,
overlay edge cases and Windows remain unverified. Saved shadps4-before-directories
fails the final fixture's inode assertion; the original SDK remains unchanged.

Final verification: all 43 native probes and one directory repeat pass. The
saved-emulator negative control fails the inode assertion using identical final
eboot/guest artifacts. All 51 host tests, 20 directory repetitions, Cargo release
and 1885 Rust tests pass (38 ignored). The descriptor regression retains all 20
verified VmLck readbacks; GL/EGL/window probes retain GPU readback mode 2.
build/directories-final-progress.log and build/update-directories-verification.py
reconcile all final reports, executable/guest-library hashes and emulator/runner
hashes in verification.json. Earlier per-feature sections describe historical
milestones; current_probe_reports points to all 43 freshly executed probes.
No emulator jobs remain; physical PS4 is untested.

At this milestone client relocation stopped at getauxval before constructors/JNI_OnLoad.
No client start, login/gameplay or physical PS4 result was established. Audit used
by the following increment:
crates/cordial-runtime/src/guest_libc.rs has an ARM-translation-specific adapter;
do not reuse its aarch64 platform, HWCAP masks or 4096-byte page size here.
Bionic getauxval.cpp requires zero plus ENOENT for absent entries. The public
SDK getauxval.lo scans the native __libc auxv pointer; its safe initialisation
and compatibility with guest metadata have not been demonstrated. Exact object
inspection is retained in build/sdk-getauxval.lo. Prefer owned guest metadata
and measured native properties over forwarding host auxiliary-vector pointers.

## Memory locking (previous increment)

mlock/munlock now call real native APIs with checked 16 KiB rounding. Mapping
metadata retains unlocked/locked/uncertain state. Actual host mlock over a hole
can return ENOMEM after locking a prefix; uncertain state prevents unsafe
madvise and growing remap until a successful lock/unlock resolves it. Protections
preserve locks; unmap/fixed replacement drop them. Moving/growing remap locks
new pages before dropping the old mapping and reports EAGAIN on lock-capacity
failure. Temporary old+new locks can exceed Linux atomic-move requirements.

The independent Linux emulator validates committed guest VMAs under its shared
memory mutex before host mlock/munlock. Initial direct host forwarding pinned a
PROT_NONE placeholder for a guest hole. Saved shadps4-before-mlock fails counter
2; shadps4-before-lock-range fails counter 16. Both final-artifact controls are
retained. The descriptor fixture uses 20 staged /proc/PID/status VmLck readbacks
with runner acknowledgement and actual emulator PID identity. It returns to
baseline after overlap/unlock/replace/unmap/locked move/shrink/error cases and
native-owned buffers. This observation protocol is emulator-specific; physical
PS4 remains untested. See runtime/MLOCK.md.

Host controls detect a no-op provider (line 446), a 16 KiB lock limit (line 454,
ENOMEM) and a 48 KiB moving-remap limit (line 466, EAGAIN). The last proves old
contents and the old 16 KiB lock survive. An initial regression was intentionally
interrupted to correct mremap's resource-limit errno; run-8efa4_pc is incomplete
and is not evidence. Its processes exited. The final regression supersedes it.

Final verification: 33 native probes and one descriptor repeat pass; nine
byte-identical earlier reports are retained (42 total). A final in-place locked
growth check changed only the descriptor guest fixture, so that probe/repeat and
both emulator controls were refreshed; all other reports match unchanged final
binaries. Each final descriptor run verifies 20 actual VmLck readbacks.
All 50 host tests, 20 descriptor repetitions, Cargo release and 1885 Rust tests
pass (38 ignored). verification.json reconciles final artifacts, reports and
emulator/runner hashes. No emulator jobs remain; physical PS4 is untested.

At this milestone client relocation stopped at closedir before constructors/JNI_OnLoad.
The later directory increment supersedes that missing import.
No client start, login or gameplay is established. The original SDK is unchanged.

## Anonymous memory advice (previous increment)

madvise now handles DONTNEED/FREE through real native fixed anonymous replacement
of tracked guest-owned mappings. The complete rounded interval is checked before
mutation; each segment keeps its protection and logical owner. Holes/untracked
native memory fail ENOMEM, malformed inputs EINVAL, other policies ENOTSUP.
Physical memory savings and pressure behaviour are unmeasured; replacement may
allocate. This is not full Linux paging. See runtime/MADVISE.md.

The descriptor NDK fixture checks complete contents, rounding, neighbours,
mixed protections, multiple owners, later writes, invalid intervals and errors.
Two workers perform 32 mapping/remap/advice cycles total. A direct native-owned
mapping is refused without mutation. Host fork tests prove read-only writes
still SIGSEGV. Negative success-only advice fails line 407; a protection-losing
control fails -21. Native read-only fault and physical PS4 remain unverified.

Final verification: 33 native probes and one descriptor repeat pass; nine
byte-identical earlier reports are retained (42 total). All 50 host tests,
20 descriptor repetitions, Cargo release and 1885 Rust tests pass (38 ignored).
verification.json reconciles final report/artifact hashes. No emulator jobs
remain. The emulator and original SDK archive are unchanged this increment.

A fresh partial name inventory is build/advice-provider-coverage.json: six
compiled host provider probes match 332 of 576 imports. It excludes jump,
native graphics and codecs, so the 244 unmatched names are NOT a list of all
remaining runtime failures or a gameplay percentage. Useful upcoming groups
include locking, descriptor events/socketpair, locale/wide conversion and stdio.

Actual client relocation now stops at mlock before constructors/JNI_OnLoad.
The client imports mlock but no munlock/mlockall/munlockall. The public SDK
libkernel exposes all four, but the emulator only registers sceKernelMlock,
whose implementation is a success-only stub. Raw mlock NID is mTBZfEal2Bw,
munlock OG4RsDwLguo (aerolib); do not register that stub as working mlock.
Next work needs real locking, errors and measured host/emulator lock evidence.
Track locks in mapping metadata so madvise cannot replace locked pages, and
handle protection changes, partial unmaps and remaps consistently. The original
SDK is unchanged. No client start, login or gameplay is established.

## ASCII character operations (previous increment)

The client imports isspace and tolower, now supplied by runtime/ctype.cpp with
Bionic ASCII rules and an intact int domain. The NDK numeric fixture explicitly
imports both symbols and checks every value -256..511 plus INT_MIN/INT_MAX,
including all bytes and EOF, with guest/native errno isolation. Host negative
controls (constant false isspace and truncated-byte tolower) both fail line 26.
See runtime/CTYPE.md. Existing locale/multibyte functions are not claimed.

Final verification: 33 native probes plus one numeric/ctype repeat pass; nine
byte-identical earlier reports are retained (42 total). All 50 host tests,
20 numeric/ctype repetitions, Cargo release and 1885 Rust tests pass (38 ignored).
Both host negative controls fail. verification.json reconciles all artifact,
report and emulator hashes. No emulator jobs remain; physical PS4 is untested.

The real client now stops at missing madvise before constructors/JNI_OnLoad.
No client start, login or gameplay is established. Next audit: mapping.cpp tracks
owned anonymous guest mappings under mapping_mutex, with 16 KiB pages. SDK
libc.a has __madvise as a direct tail jump to madvise (public object inspected
at build/sdk-madvise.lo); libkernel exports madvise and supplies the imported NID.
The emulator aerolib lists Jahsnh4KKkg for madvise but no implementation was
found. SDK mman.h uses Linux MADV values; do not assume raw BSD semantics match,
especially DONTNEED. Actual page-content effects, permissions and unmapped-range
errors need tests; a success-only advice stub cannot satisfy this contract.
Search docs/traces returned no madvise evidence. Public SDK and emulator source
were inspected, not proprietary client disassembly.

## TCP accept, listen and shutdown (previous increment)

The guest provider now calls actual native listen/accept/shutdown. accept uses
local IPv4/IPv6 storage, bounded guest copies and the full returned address
length. Null address ignores its length pointer. Accepted O_NONBLOCK and
FD_CLOEXEC are explicitly cleared; failure closes the new descriptor. Errors
are translated while preserving native errno. The emulator accept path needed
full address storage and bounded conversion, plus initialized accepted socket
type for stream flag handling. Original SDK remains unchanged.

The extended NDK socket fixture uses 50 real loopback TCP connections per run,
all address capacities 0..17 (IPv4) and 0..29 (IPv6), guarded output, no-pending
accept, null address, flag readback, invalid descriptors and directions. Two
messages arrive in delayed one-plus-four byte writes and require MSG_WAITALL.
Half-close yields EOF while reverse-direction replies still work. The saved
build/emulator-fd-build/shadps4-before-accept fails the final fixture; corrected
emulator passes. Physical PS4, raw BSD inheritance, accept4, interruption and
resource-exhaustion paths remain unverified. See runtime/SOCKETS.md.

Final verification: 33 native probes plus two socket/addrinfo repeats pass.
Nine earlier reports are retained only for identical binaries (42 total).
All 50 host tests, 20 socket repetitions, Cargo release and 1885 Rust tests
pass (38 ignored). The old emulator fails the final fixture at fragmented
MSG_WAITALL (line 114); the host unbounded-copy control fails at line 42.
verification.json records final report/artifact/emulator hashes. No emulator
jobs remain. Physical PS4 has not been tested.

The real client now stops at missing isspace before constructors/JNI_OnLoad.
Further imported character functions include tolower and __ctype_get_mb_cur_max.
Local NDK ctype.h defines ASCII classification/conversion independently of
locale; investigate multibyte/locale state before implementing MB_CUR_MAX.
The same client imports localeconv/newlocale/uselocale/freelocale and
mbsrtowcs/wcrtomb/mbrtowc/mbtowc, so a coherent guest locale/UTF-8 adapter is
needed; do not forward SDK wide-character APIs (its wide libc objects use
16-bit wchar_t, as previously established). Existing semantics are in
crates/cordial-runtime/src/guest_libc.rs:620 onward and vendored
third_party/mcpelauncher-linker/bionic/libc/bionic/locale.cpp. The existing Rust
handlers target another guest ABI; reuse behaviour, not their register layout.
No client start, login or gameplay is established.

## Address information (previous increment)

The native provider now exports getaddrinfo/freeaddrinfo/gai_strerror/getnameinfo.
Android's 48-byte addrinfo layout is converted into separately owned nodes and
canonical names; partial failures release all allocations. IPv4/IPv6 address
conversion is shared with sockets. Android error/flag values and 64-bit
getnameinfo capacities are translated explicitly. The unchanged Android 15
built-in service table supplies 545 entries without /etc/services. Real DNS,
PTR, numeric addresses, named services, output bounds and allocation failures
are covered. See ports/orbis/runtime/ADDRINFO.md for exact supported behaviour.
AI_ADDRCONFIG still uses native configured-family policy for named AF_UNSPEC;
Android per-network connectivity policy is not reproduced.

The SDK's existing socket-creation fallback was blocked by an emulator abort
on unknown type bits. The independent emulator now returns EPROTONOSUPPORT,
allowing the SDK to retry and set actual CLOEXEC/NONBLOCK flags. Native readback,
EAGAIN and invalid-type failure are tested. The original SDK is unchanged.
Controls fail with the old emulator, the pre-service provider, and a fabricated
constant host address. The pre-service control explicitly has a different eboot
but the same final Android guest fixture.

Final verification: 33 affected/new native probes and two identical-artifact
addrinfo/socket repeats pass; nine byte-identical earlier reports are retained
(42 probes total). All 50 host tests, 20 addrinfo repetitions, Cargo release and
1885 Rust tests pass (38 ignored). verification.json reconciles artifacts and
reports. These are host/emulator results, not physical PS4 results.

The real client now stops at missing accept before constructors/JNI_OnLoad.
No client start, login or gameplay is established. Next actual socket imports
include accept, listen, shutdown, socketpair and select. Audit accept's bounded
IPv4/IPv6 output and accepted-socket type before adding guest support; the
emulator currently uses IPv4-sized accept storage and its accepted PosixSocket
constructor does not initialize the derived socket_type member. Preserve the
saved emulator build/emulator-fd-build/shadps4-before-socket-types as a control.

## Poll (previous increment)

The new provider exports poll with Android uint32_t nfds_t, local native
pollfd storage and bounded revents-only copies. BSD/Android write-normal
aliases and write-band values are translated both ways. Negative descriptors
are ignored; ERR/HUP/NVAL remain unsolicited output events. Unsupported flags,
including RDHUP (not BSD INIGNEOF), fail ENOTSUP. The explicit count bound is
65536. No successful readiness or timeout is fabricated.

The NDK fixture exercises real pipes, a native-prepared IPv4 TCP pair, IPv4/IPv6
UDP including zero datagrams, partial reads, duplicate descriptors, unaligned
canaries, delayed-thread wake, actual timeouts, HUP/EOF/NVAL, and TCP half-close
with a reply in the still-open direction. Existing native sys_shutdown returned
-1 unconditionally; the independent emulator now calls actual shutdown and
reuses the socket errno translator. The generic filesystem errno conversion
is insufficient for ENOTCONN. Native fixture errors cover EBADF/ENOTSOCK/EINVAL/
ENOTCONN. Urgent/band traffic, signal interruption and physical PS4 are untested.

Host constant-zero poll fails line 32. Final-artifact emulator controls fail
line 32 without the extended flags and line 55 without real shutdown. The
corrected native poll fixture passes. The official client now refuses
freeaddrinfo before constructors/JNI_OnLoad; the diagnostic expectation matches.
No client start, login, gameplay or PSN behaviour is proved.

Final verification: all 32 affected/new native probes and identical-artifact
poll/socket repeats pass. Nine earlier reports are retained only for byte-
identical guest binaries (41 probes total). All 49 host tests and 20 poll
repetitions pass; Cargo release and 1885 Rust tests pass (38 ignored).
verification.json contains reconciled report/artifact/emulator hashes and both
negative controls. No emulator jobs remain; physical PS4 is unverified.

Next resolver audit: the real client imports freeaddrinfo, gai_strerror,
getaddrinfo and getnameinfo. These need a coherent owned-list adapter, not
forwarded pointers. Android addrinfo is flags/family/socktype/protocol/addrlen,
then canonname at 24, addr at 32, next at 40; native SDK swaps addr/canonname.
Android EAI errors are positive 1..14, SDK errors negative. AI_NUMERICSERV is
Android 8 vs native0x400, ADDRCONFIG 0x400 vs native0x20, V4MAPPED0x800 vs8,
ALL0x100 vs0x10; NI flags also differ. Reuse socket family/address conversion
and existing network initialization. Check numeric IPv4/IPv6, service/flags,
real DNS, allocation/free ownership, errors and zero/failure output explicitly.
Do not map Android defaults or AI_ADDRCONFIG to native behaviour by assumption.

## Descriptor ioctl (previous increment)

The new ioctl provider translates Android's 32-bit request word to native BSD
FIONBIO/FIONREAD/FIOCLEX/FIONCLEX and uses actual native ioctl operations.
Unknown requests return ENOTTY without reading varargs; no-argument requests
also avoid guest va_arg. Four-byte local copies preserve unaligned canaries,
failure output and native errno. UDP FIONREAD explicitly returns ENOTSUP on
both backends: BSD counts the receive queue, Linux counts the next datagram.
A MSG_PEEK workaround can consume a pending SO_ERROR and is not acceptable.
Native PEEKLEN is only a research lead. See ports/orbis/runtime/IOCTL.md.

The NDK fixture verifies nonblocking flags/EAGAIN, close-on-exec readback,
5/3/0 pipe bytes, 12/9/0 TCP bytes and content, bounds/errors and UDP refusal.
The TCP listener/accept are native fixture setup, not guest APIs. Host no-op
FIONBIO and constant-zero FIONREAD controls fail. The same native artifact
fails on shadps4-before-ioctl (pipe ENOTTY) and passes on the corrected emulator.
The emulator routes four native requests to real Linux ioctl and distinguishes
getsockopt on an existing non-socket (ENOTSOCK) from an invalid FD (EBADF).
Original SDK archives and the sibling emulator remain unchanged.

The official client now refuses poll, still before constructors/JNI_OnLoad.
The diagnostic initially failed its old expected-ioctl assertion; its expected
stoppage now matches the actual poll import. This is not a client startup.
Final verification: all 33 affected/new native reports pass, plus identical-
artifact ioctl/socket repeats. Seven older reports are retained only for
byte-identical guest artifacts (40 total probes). All 48 host tests and 20 ioctl
repetitions pass; Cargo release and 1885 Rust tests pass (38 ignored).
verification.json records reconciled hashes and negative controls. No emulator
processes remain. Physical PS4 and client startup are not verified.

Next poll audit: NDK nfds_t is unsigned int (32 bits), whereas installed SDK
poll.h declares unsigned long (64 bits); FreeBSD 9 uses unsigned int. Both
pollfd layouts are int/short/short (8 bytes). SDK poll.lo is empty and poll is
a libkernel export, so there is no libc word/bit conversion. Basic six flags
match; Android POLLWRNORM=0x100 vs BSD POLLOUT=4, POLLWRBAND=0x200 vs BSD0x100,
and Android POLLRDHUP=0x2000 conflicts with BSD POLLINIGNEOF. Do not forward
extended bits unchanged. Emulator posix_poll currently accepts only six basic
bits, already tested by looper_backend_probe; add an NDK boundary fixture with
actual socket/pipe readiness, timeout, HUP/NVAL, negative FDs and error isolation.
Primary BSD reference: https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/sys/poll.h

## Socket addresses, UDP and integer options (previous increment)

Nine socket exports now use real native descriptors with Android/Orbis address,
family, flags, option and errno translation. IPv4/IPv6 binary UDP loopback,
all short address-buffer lengths, peer names, zero datagrams, socket flags,
integer options and real ICMP errors pass host/native emulator probes.
Network setup is shared with the DNS provider. Both getsockname's full output
length and getsockopt's copied output length are preserved. Unsupported families,
message flags and option layouts fail explicitly; there are no success stubs.

The emulator needed the libkernel name-query aliases, actual IPv6 address storage,
zero-datagram sender addresses, ssize_t-width send/sendto errors and native errno
conversion inside SO_ERROR. Independent negative controls catch full-buffer
copying, unsigned-looking sendto errors and the wrong SO_ERROR errno domain.
See ports/orbis/runtime/SOCKETS.md and verification.json for detailed scope.
TCP_NODELAY setting/readback is checked on stream sockets, but TCP data exchange,
listen/accept/shutdown and message vectors are not verified/implemented as guest
adapters. Native MSG mappings follow the BSD contract; physical PS4 is untested.

Verification: 47 host tests pass, with 20 socket repetitions. All 32 affected
or new native emulator probes pass, plus identical-artifact socket and resolver
repeats. Seven older reports are retained only for byte-identical guest
artifacts. Cargo release and 1885 Rust tests pass (38 ignored). Final-artifact
controls fail on both the pre-socket and pre-SO_ERROR emulator binaries; the
full-copy host control also fails. See verification.json for exact hashes.

The official client now refuses ioctl before constructors/JNI_OnLoad. Next audit
Android ioctl requests and real Orbis descriptor operations; then continue with
remaining socket/message/address-resolution imports. Do not infer gameplay from
these standalone network fixtures.
Initial ioctl audit: NDK declares a 32-bit request parameter; the SDK uses
unsigned long and forwards one vararg to _ioctl unchanged (SDK object inspected
after searching docs/traces). Android FIONREAD/FIONBIO are 0x541b/0x5421; the
SDK lists them only with LINUX_ prefixes, so do not forward requests unchanged.
Emulator kernel_ioctl currently returns ENOTTY for non-Device file types,
including sockets. Verify native request numbers, pointed-int canaries and
actual descriptor flag/queued-byte changes; unsupported requests must fail
without fetching nonexistent varargs.

## IPv4 resolver and native DNS (previous increment)

gethostbyname now uses the real reentrant native resolver, with a growing
per-thread result buffer, explicit Android hostent layout and a separate
__get_h_errno cell. Network module/init failures remain explicit. Numeric IPv4,
real DNS, NXDOMAIN, four live result/error cells and concurrent DNS are exercised.
Host injections check buffer growth and NETDB_INTERNAL translation.

The native backend exposed two independent emulator issues: sceNetGetDnsInfo
returned success without writing addresses, and fcntl did not support sockets.
It now returns configured IPv4 DNS server addresses and their count; socket
flags operate on the real Linux descriptor. SDK res_msend.lo also passes its
O_CLOEXEC (octal 04000000 = hex 0x100000) to F_SETFL. The emulator ignores that creation-only bit,
consistent with BSD masking; only F_SETFD changes FD_CLOEXEC. This is inferred
for physical Orbis. Native sceNetInit is still a dummy in the emulator.
SDK early resolver-error cleanup and getsockname import alias remain limitations.

Verification: 46 host tests and 20 resolver repetitions pass; Cargo release
and 1885 Rust tests pass (38 ignored). Native validation covers 31 regression
probes, five focused reruns after correcting the O_CLOEXEC mask, and final
identical-guest repeats of both DNS probes. Seven earlier probe reports are
retained only for byte-identical guest artifacts. The regression/final emulator
hashes are recorded separately in verification.json. Both original DNS-info
and pre-flag-fix binaries fail the same final native backend artifact; a
fabricated constant host result also fails. No physical PS4 proof exists.

The client now refuses getsockname before constructors/JNI_OnLoad. Next implement
the socket address ABI bridge; Orbis sockaddr includes a length byte and uses
different IPv6 constants. Do not pass Android sockaddr buffers straight through.
See ports/orbis/runtime/RESOLVER.md for scope and source evidence.
The inspected client imports socket/connect/bind/listen/accept/accept4,
getsockname/getpeername, getsockopt/setsockopt, shutdown, sendto/sendmsg,
recvfrom/recvmsg, getaddrinfo/freeaddrinfo/gai_strerror and inet_pton/inet_ntop.
Prioritize real loopback exchange plus short address-buffer canaries and
IPv4/IPv6 family translation. Native getsockname already has an emulator
implementation; its libkernel alias is missing while libScePosix is registered.
Compiled header audit (build/socket-abi-{orbis,android}.o): sockaddr_in is
16 bytes and sockaddr_in6 28 on both; family is byte 1/width 1 on Orbis versus
byte 0/width 2 on Android. Port/address/flow/scope offsets match, AF_INET6 is
28 versus 10, and socklen_t is 4 bytes on both. Native sockaddr_storage has
ss_family at byte 0 despite the concrete address length byte; avoid reading
that field as the concrete address family. Header evidence is not kernel proof.

## Native semaphores and 32-bit wide memory (previous increment)

Five unnamed semaphore exports now use real Orbis kernel semaphore objects with
native storage outside Android's 16-byte/4-byte-aligned object. Wait blocks,
post supplies a permit, trywait reports EAGAIN, counts are bounded by INT_MAX,
and failed init retains guest storage. Process-shared init returns ENOSYS.
The fixture checks 128 concurrent independent lifecycles and four consumers
exchanging 512 tokens, with no completion before a post and one after one post.
Timedwait/getvalue, signal safety and cancellation are not implemented/claimed.
The emulator patch fixes INT_MAX signal overflow and protects registry lookup/
create/delete, retaining objects while waits are in flight. Its pre-change
binary is kept locally and fails the same final native overflow check.

Six wide-memory/string exports use explicit 32-bit signed code-unit operations.
IMPORTANT CORRECTION: installed SDK headers say sizeof(wchar_t)==4, but libc.a
wcslen/wmemchr/wmemcmp use 16-bit loads and 2-byte strides. Direct forwarding
failed the native length probe. Local loops and byte copy/move avoid those SDK
wide functions, with -fno-builtin preventing lowering back to them. Do not
forward future wide/locale/multibyte operations based on header sizeof alone.
The SDK archive is unchanged. Tests cover supplementary-plane values, embedded
zero, INT_MIN/-1/INT_MAX ordering, overlap, pointers, errno and canaries.

Verification: all 45 host tests pass, including 20 repetitions each of the new
semaphore and wide-memory fixtures. All 36 native emulator probes were rerun
against the final artifacts and passed, plus identical-artifact repeats of
both new probes. Cargo release and 1885 Rust tests pass (38 ignored). The
original-emulator overflow control fails with the same final guest artifacts.

Client relocation now refuses gethostbyname. Next audit native DNS/network
initialization and hostent/address ABI; this is not yet login or gameplay.
Initial source audit: this emulator has dummy sceNetInit and stubbed
sceNetResolverDestroy (network/net.cpp), although StartNtoa performs real
host resolution. Do not treat successful init/destroy as validated lifecycle.
SDK libc.a exports gethostbyname/getaddrinfo, but exports alone do not establish
a working Orbis DNS path. NDK uses __get_h_errno, SDK __h_errno_location;
hostent fields appear compatible but still need compiled layout/readback checks.
See ports/orbis/runtime/SEMAPHORES.md, WIDE_MEMORY.md and verification.json
`semaphores_and_wide_memory` for exact evidence. Nice/futex, locale conversions
and physical PS4 remain unfinished. No constructors/JNI_OnLoad have run.

## Thread IDs, identity syscall dispatch and priority boundary (previous increment)

gettid now uses native scePthreadGetthreadid. Android x86-64 syscall numbers
39/102/107/110/186 dispatch to getpid/getuid/geteuid/getppid/gettid; other numbers,
including futex, return Android ENOSYS without reading arguments or memory.
Four live worker IDs are independently checked against native IDs and each other.
The emulator IDs are its guest-thread identities, not Linux host TIDs.

Orbis setpriority/getpriority return explicit ENOTSUP (invalid selectors EINVAL).
They DO NOT implement nice changes. BSD process scope versus Linux task scope
is a compatibility concern; physical Orbis scope is INFERRED and not tested.
The SDK libkernel.so does export both symbols even though libc.a does not define
them. The emulator's pthread priority setters only update metadata and lack
_thr_setscheduler. Do not use their success as proof of real scheduling.
Linux-host priority changes and native readback are tested on worker threads;
main-thread nice remains unchanged. Host injections distinguish legitimate -1
nice from ESRCH. PID-substitution and no-op-nice controls both fail.
Verification: 43 host tests, 20 process-control repeats, 22 affected/new native
emulator probes and one identical-artifact repeat; 12 earlier reports retained
for byte-identical executables/guest libraries. Cargo release and 1885 Rust
tests pass (38 ignored). See ports/orbis/runtime/PROCESS_CONTROL.md and
verification.json `process_control`.

At this previous increment relocation refused sem_init. The current native
kernel semaphore adapter avoids the uncertain SDK ksem ABI and advances the
client through semaphores and wide memory to gethostbyname.

## Fortified block I/O (previous increment)

__fread_chk/__fwrite_chk now enforce compiler-known capacities and reuse the
opaque FILE adapter. Non-overflowing requests above capacity abort. Plain and
fortified fread/fwrite now reject size*count overflow before native I/O, returning
zero with Android EOVERFLOW and a stream error flag. Native errno is preserved.
The flag is set under native stream locking; Orbis uses audited SDK __fseterr.

The NDK fixture checks exact bounds, full/partial elements, zero-size transfers,
canaries, file position, EOF/error/clearerr, standard-stream identity translation
and independent native readback. Host subprocesses prove both SIGABRT bounds
failures. Removing the flag or the bounds checks fails separate controls.
Verification: 42 host tests, 20 repeated block-I/O runs, five affected/new
native emulator probes plus an identical-artifact repeat, Cargo release build
and 1885 passing Rust tests (38 ignored). Earlier native reports are retained
only for byte-identical executables and guest libraries. See
ports/orbis/runtime/BLOCK_IO.md and verification.json `fortified_block_io`.

At this previous increment the client refused setpriority. The current identity
and explicit-priority-boundary providers advance relocation to sem_init;
actual Orbis nice support remains unimplemented.

## Scheduler yield and Android PRNG (previous increment)

sched_yield now calls native scePthreadYield on Orbis and adapts host sched_yield
errors. The Orbis function is void; its return register is not a status. The NDK
probe counts 1,024 real native calls from four workers and preserves errno.
A success-only no-op adapter fails the independent call count.

rand/srand/random/srandom share a synchronized default BSD 31-word engine matching
Android's public implementation. The unmodified BSD reference is retained with
its license and compiled separately to generate independent golden vectors:
128 unseeded values and 128 values for eight boundary seeds through both aliases.
A four-worker multiset check covers 1,024 shared draws. Mapping seed zero to one
fails the control. No cryptographic, initstate/setstate or fairness claims.
See ports/orbis/runtime/SCHEDULER.md, RANDOM.md and verification.json
`scheduler_and_random` for exact scope and reports. Verification: 40 host tests,
20 repetitions each of scheduler/random, 27 native emulator probes plus both
new probes repeated with identical artifacts, Cargo release build and 1885
passing Rust tests (38 ignored).

At this previous increment the client refused __fread_chk; the fortified block
I/O increment above advances relocation to setpriority. Reference files remain
at build/reference-fortify.cpp and build/reference-stdio.cpp.

## Detached pthreads (previous increment)

pthread_detach now calls the native thread implementation. Detached creation
attributes are supported and attr_getdetachstate reads native state with Android
ABI translation. The previous blanket ENOTSUP is removed. Native pthread owns
stack/handle reclamation; the caller must retain guest code and TLS callbacks
until execution has ended. Arbitrary concurrent dlclose remains unsupported.

The real NDK fixture checks parent/self detach, initially detached creation,
explicit pthread_exit and four TLS destructor notifications. An independent
native attribute reader checks each live thread before and after detach. The
success-without-detaching negative control fails. DSO/key mappings are retained
through process exit; notification is not proof of native thread termination.
Verification: 37 host tests, 20 detach repetitions, 25 native emulator probes
and two identical-artifact detach repeats; Cargo release build and 1885 passing
Rust tests (38 ignored). See ports/orbis/runtime/DETACH.md and verification.json
`detached_threads` for exact reports and hashes.

At this previous increment the client refused sched_yield. The scheduler/PRNG
increment above advances relocation to __fread_chk.

## Android clocks and error strings (previous increment)

Five clock/sleep exports now translate Android IDs, time structures and errno.
Realtime, monotonic, coarse and process/thread CPU clocks are covered; RAW,
BOOTTIME, alarm and TAI clocks explicitly fail. The independent Linux emulator
patch corrects PROF to include both user and system CPU and supports CPU clock
resolution. Physical Orbis CPU semantics remain INFERRED from FreeBSD's contract.
Host signal interruption is tested; physical console signal delivery is not.

Four strerror exports implement Android numeric messages, POSIX/GNU return rules,
bounded writes and per-thread unknown-message storage. The public AOSP error table
is pinned with its BSD license and regenerated against Android headers.

Verification: 36 host tests; ten repeats each of clock/error-string fixtures;
24 native emulator probes plus repeats of both new probes; Cargo release build
and 1885 passing workspace tests (38 ignored). Deliberately wrong monotonic IDs, shared message storage,
and GNU static-message returns fail. The same final clock artifact fails with
the pre-clock emulator. See ports/orbis/runtime/CLOCKS.md, ERROR_STRINGS.md and
ports/orbis/verification.json `time_and_error_strings` for exact evidence.

At this previous increment the client refused pthread_detach; the detached
thread increment above now advances relocation to sched_yield. No JNI_OnLoad, login/gameplay or physical PS4 execution has
been demonstrated. This remains a port in progress, not an installable game.

## Removal, numeric conversion and fatal/process imports (previous increment)

The libc provider now implements remove with the native path/errno policy and
an EPERM/EISDIR directory retry guarded by no-follow lstat. NDK tests remove
files, open-file names, directories and symlinks; targets remain intact and a
native check confirms final fixture absence. A host permission test verifies
EACCES and file retention. The separate emulator patch catches unlink/rmdir
path lookup exceptions instead of aborting on non-directory components.

Fourteen text-to-number exports cover signed/unsigned integers, float/double and
integer locale ABI aliases. Integers use an allocation-free ASCII parser with
checked magnitude/range handling, all bases 2..36 and current Android prefixes.
Float conversion adapts native errno; binary128 remains unavailable. Independent
NDK base encoding checks 1,400 values across all supported radices.

system(NULL) reports no shell; commands return -1/Android ENOSYS without running
atfork callbacks. abort, __assert and __assert2 really terminate; three host
subprocesses verify SIGABRT and assertion diagnostics. These do not provide a
shell, successful process cloning or physical-console signal proof.

Verification: 33 host tests, ten repeats each of descriptor/numeric/finalizer
fixtures, 22 native emulator probes plus descriptor and numeric repeats; Cargo
release build and 1885 passing Rust tests (38 ignored). Negative directory-retry,
integer-ERANGE and same-artifact prepatch-emulator controls fail. See
ports/orbis/runtime/REMOVE.md, NUMBERS.md, ATFORK.md and verification.json
`removal_numbers_process` for precise scope and evidence.

At this earlier increment relocation progressed through remove, atoi, system,
abort and __assert to clock_gettime. The current clock/error-string increment
above advances it to pthread_detach.

## Android formatted output

The stdio provider now exports 14 printf-family/fortified functions through the
existing opaque stream translation. A shared validator also protects Android
logging from binary128/extended80 varargs mismatch. Unsupported long-double,
wide and %m formats fail explicitly; scanning is still unavailable. See
ports/orbis/runtime/FORMATTED.md for supported formats and exact limits.

A hash-pinned local SDK __stdio_write wrapper fixes empty-vector stdout flushes
and preserves real write errors. The independent emulator patch registers the
missing POSIX writev NID with its existing implementation. Neither the installed
SDK nor the sibling emulator was modified. Pre-callback and pre-alias controls
fail; the latter uses the final native artifact. Native tests include independent
empty-flush/closed-descriptor checks and two threaded writers with exact readback.

Verification: 31 host tests, ten format repeats, six host fatal-format cases,
21 native emulator probes plus an identical-artifact format repeat; Cargo release
build and 1885 passing Rust tests (38 ignored). Exact reports and hashes are in
verification.json `formatted_output`. Physical PS4 remains untested.

At the formatted-output increment the client refused remove. The subsequent
removal/numeric/fatal providers above advance relocation to clock_gettime.

## Android native window, JNI Surface and EGL

The Android provider now implements native-window ownership and geometry through
an actual libjnivm android/view/Surface peer. fromSurface acquires a native
reference; Java release and reference destruction release the peer. EGL window
surfaces hold references through deferred deletion, and platform detach refuses
outstanding Android references. Dimensions come from the native display backend.
The NDK/PS4 fixture performs two EGL/GPU cycles and four presentations through the
JNI-returned window. See ports/orbis/runtime/WINDOW.md and verification.json
`window` for scope, controls and exact reports. Verification: 29/29 host tests,
20 repeated host window tests, 20 native emulator probes plus an identical-artifact
window/GPU repeat, Cargo release build and 1885 passing Rust tests (38 ignored).
All emulator groups were cleaned up.

At the window increment the client stopped at `fprintf`; formatted output above
now resolves that import. Client activity/Surface bootstrap remains unverified.

## Android looper and native readiness

The Android provider now implements prepare/forThread/acquire/release/addFd/
removeFd/wake/pollOnce using per-thread ownership, native pipe wakeups and poll.
NDK tests exercise timing, thread transfer/exit, callback replacement, pending
registration removal, HUP/NVAL and repeated lifecycles without descriptor leaks.
The independent emulator patch adds real host pipe/poll behavior. A same-artifact
prepatch control and a deliberately leaking host implementation fail the tests.
See ports/orbis/runtime/LOOPER.md and verification.json `looper` for scope/evidence.
Verification: 28/28 host tests; ten repeats of each new host probe; 19 native
probes plus identical-artifact repeats of both new probes; Cargo release build
and 1885 passing Rust tests (38 ignored). All emulator groups were cleaned up.

At that increment the client diagnostic stopped at `ANativeWindow_release`.
The subsequent JNI Surface/window bridge above resolves that import; actual
client activity integration remains ahead. Roblox has not started, logged in
or played; physical PS4 is still unverified. The Android event loop is not yet
connected to application/window events, input or rendering.

## Atfork registration and fork failure

Atfork callbacks now have real DSO-owned registration, ordered dispatch and
selective cleanup after C++ finalization. The NDK fixtures exercise the CRT's
hidden pthread_atfork wrapper and real fork import. Fork deliberately returns
-1/Android ENOSYS with prepare/parent callbacks; no child process is created.
Native process cloning remains unsupported. See ports/orbis/runtime/ATFORK.md.
Host verification: 26/26 tests and 20 repeated finalizer/atfork runs; Cargo
release build and 1885 passing Rust tests (38 ignored). Native reports and
exact artifact hashes are tracked under `atfork` in ports/orbis/verification.json.
All 17 affected native probes pass in shadPS4, including an identical-artifact
finalizer/atfork repeat. Every emulator process group was cleaned up.

At that increment the client diagnostic stopped at `ALooper_acquire`, before
constructors. The subsequent looper provider above resolves that import.
Roblox has not started, logged in or played, and physical PS4 is unverified.

## Android C++ finalizers

The libc provider now implements `__cxa_atexit` / `__cxa_finalize` with a separate
DSO-aware callback registry. NDK CRT fixtures verify reverse-order destruction,
reference-counted unload/reload, recursive and cross-thread callbacks, global
finalization without duplicates, and native process exit with a guest library
still loaded. The final marker is emitted by the exit checkpoint, after guest
destructors run. See ports/orbis/runtime/FINALIZERS.md for boundaries and evidence.
Verification: 26/26 host tests, 20 repeated host finalizer runs, 17 native emulator
probes plus an identical-artifact finalizer repeat, Cargo release build and
1885 passing Rust tests (38 ignored). All emulator groups were cleaned up.
Exact reports and artifact hashes are in ports/orbis/verification.json `finalizers`.

At that increment the real-client diagnostic stopped at `__register_atfork`.
The subsequent atfork adapter above advances relocation but still refuses process
cloning explicitly. No Roblox login/gameplay or physical PS4
verification exists.

## Native lstat and SDK binding

Android lstat now uses the guest-directory resolver and explicit stat conversion.
Native calls reach libkernel's lstat through the 120-byte kernel layout. Compiled
SDK/libc++ callers are wrapped back into the SDK layout. The build generates a
verified libc copy excluding only lstat.lo; all 1480 remaining members retain
identical bytes. Original SDK files are unchanged. A pre-package ELF guard rejects
the old defined SDK stub, and a modified SDK is refused by the overlay generator.

NDK and native SDK fixtures check normal files, directories, symlinks, chains,
dangling links, trailing slash, errno and canaries. Host links are staged only in
isolated emulator data folders. The independent emulator patch adds actual host
lstat and maps a path-search ENOTDIR exception to an error instead of aborting.
The prepatch binary is kept for a same-artifact negative control. The host control
which replaces lstat with stat fails. See ports/orbis/runtime/STAT.md and verification.json
`lstat` for details. Procfs metadata, general native readlink/symlink creation,
non-host emulator backends and physical PS4 remain outside this verified scope.

At this earlier increment the real-client diagnostic stopped at `__cxa_finalize`, before constructors.
Destructor registration/finalisation must respect library lifetime; do not insert
a no-op finaliser to advance the guard. Roblox has not started or played.

## readlink application compatibility

The libc provider now exports readlink with guest-directory resolution,
byte-count/truncation/no-terminator semantics and errno isolation. Host calls use
real Linux symlinks. Orbis supplies the exact virtual `/proc/self/exe` entry as
`/app0/eboot.bin`, matching the loader's application executable contract, after
checking that file through the corrected kernel stat bridge. This is not an
arbitrary native executable-path lookup, a complete proc filesystem or PRX
support. Ordinary Orbis symlinks still return Android ENOSYS because the installed
SDK readlink is a failure stub. Do not claim general native symlink support.
See ports/orbis/runtime/PATHS.md and verification.json `readlink` for scope/tests.
At that increment the diagnostic stopped at `lstat`, before constructors. There is
still no working Roblox client or physical PS4 verification.
The installed libkernel exports `lstat`, but libc.a's `lstat.lo` delegates to
`fstatat.lo`, which returns ENOSYS. The subsequent lstat increment above resolves that binding and emulator gap.
SDK audit object hashes remain in the readlink verification section.
No SDK or sibling-repository files were changed.

## Android mremap and mapping ownership

The provider tracks its anonymous mappings under a native mutex. Protection
changes, partial unmaps and fixed replacements split/update those intervals.
`mremap` supports same-size requests, shrinking, safe in-place growth and
MREMAP_MAYMOVE relocation of a contiguous range from one provider allocation.
Moves preserve contents and each segment's protection, including PROT_NONE;
new pages are zero-filled and inherit the final segment's protection. A hint
is accepted for growth only when it returns the exact free tail; live neighbours
are never deliberately overwritten. Untracked ranges, holes and ranges spanning
separate allocations fail EFAULT. Fixed destinations, DONTUNMAP and zero-size
cloning remain explicitly unsupported (ENOTSUP); malformed flags fail EINVAL.

Metadata capacity is reserved before native changes. On failed mprotect, known
pages are restored: a host test reproduced Linux changing the first VMA before
failing at a hole. Failure to restore a known permission is fatal rather than
returning with falsely unchanged state. External/native mappings remain outside
the ownership registry; this is not a general process VMA inventory.

NDK probes cover shrink, in-place growth, forced movement, contents/zero tails,
PROT_NONE, neighbour preservation, holes/replacement ownership and two concurrent
Android threads. Host-only child faults verify relocated read-only pages; a
control dropping that protection fails. The partial-mprotect rollback test fails
before the correction and passes afterwards. Native fault enforcement and native
failed-partial-protect behaviour are not established by these host tests. The
emulator source currently skips free VMAs during mprotect, a remaining difference
from Android; do not infer hole/error compatibility from emulator success.
At that increment the diagnostic stopped at `readlink`, before constructors. See
verification.json `anonymous_remap` for exact reports. No physical PS4 test.

The emulator runner now waits for the entire isolated process group, not just
xvfb-run. A live descendant that ignores SIGTERM is killed after the grace
period, and a run cannot pass without complete group cleanup. Actual completed
probes were observed leaving emulator descendants alive during shutdown; this
could overlap later probes. The synthetic regression reproduces an exited
wrapper with a live SIGTERM-ignoring child. Run it with
`python3 ports/orbis/test-emulator-cleanup.py`. Final client/descriptor/repeat
reports record `cleanup_complete`; earlier guest results remain separately valid.
The cause of the interrupted build jobs was not established.

## Anonymous Android memory mappings

The libc provider now implements `mmap`, `mprotect` and `munmap` for private
anonymous memory with 16 KiB alignment/rounding, zero fill, fixed replacement,
protection bits and Android errno isolation. Linux host placement reserves an
aligned interval before replacing only its own pages. MAP_NORESERVE is treated
as an allocation hint; native allocation must still succeed. File mappings,
shared mappings and unsupported flags (including MAP_FIXED_NOREPLACE) return
Android ENOTSUP. This remains a partial mmap implementation, not general VM
compatibility. In particular it is not enough to run the client.

NDK probes check all bytes across three pages, zero-filled fixed replacement
without changing adjacent pages, protection transitions, release and invalid
requests. A host-only child writes to a read-only guest mapping and must die
with SIGSEGV. A no-op mprotect control fails that check. The emulator verifies
successful protection calls and restored bytes, not fault enforcement or real
PS4 behaviour. Current evidence is in verification.json `anonymous_mapping`.
At that increment the client diagnostic stopped at `mremap`, before constructors.

## Android page-size boundary

The shared libc provider now exports `getpagesize()` and the two distinct
Bionic `sysconf` page-size selectors (`_SC_PAGESIZE=0x27`, `_SC_PAGE_SIZE=0x28`).
All report the port's 16384-byte granularity, including the host ABI harness.
Other `sysconf` selectors currently fail with Android EINVAL; processor counts,
limits and physical-memory queries are **not implemented**. Native selectors
must never be forwarded using Android's numeric enumeration.

The NDK descriptor fixture checks both aliases, unsupported names, and guest
and native errno preservation. Removing the second alias is the negative control.
See `verification.json` section `page_size` for current execution evidence.
This page-size increment preceded the partial anonymous mmap implementation above.

Next mmap work has two emulator obstacles identified by **source inspection**
(not yet experimentally corrected): in the pinned separate shadPS4 checkout,
`core/address_space.cpp` selects MAP_SHARED for every file mapping and the
`MemoryManager::MapFile` callback does not pass the private/shared distinction;
`kernel/memory.cpp::posix_msync` unconditionally returns success. A private COW
and a shared writeback fixture must distinguish these before accepting native
file mapping results. Keep the loader's eager private snapshot adapter separate:
it requires a complete pread and cannot supply shared/writeback semantics.
Native SDK MAP_ANON is 0x1000 (Android 0x20), MS_SYNC is 0 (Android 4).
Check alignment, EOF tails, protection changes, MAP_FIXED ownership and failures
with independent NDK fixtures. Do not silently map unsupported flags to success.

## Verified

- `cargo build --release --locked`: passed for the original Linux workspace.
  Log copied to `build/cargo-build.log`. This was a default-feature build, not a
  VR build or an authenticated runtime test.
- `cargo test --workspace --locked`: passed; 1,885 passed, 0 failed, 38 ignored
  across 35 test-result groups. Log: `build/cargo-test.log`.
- Standalone host controls: VM roundtrip, libjnivm roundtrip, synthetic Android
  ELF load/RELR/constructor/unload, private file-map errors and zero-filled tail.
- OpenOrbis: VM, JNI, and loader probes compile and link into ELF/FSELF eboots.
- shadPS4 `0.18.0`, revision `e3ce810f3a653f43ac64ebab63023de281a4103a`:
  VM and JNI pass in `build/orbis-loader/emulator-runs/run-d7jxee2h/`;
  the final loader fixture passes in `build/orbis-loader/emulator-runs/run-darqhn_y/`.
  Each result was written by the guest. The loader log contains:

  ```text
  BEGIN loader init; Roblox not loaded
  PASS missing DT_NEEDED dependency rejected
  PASS loader symbol registration/call/missing-symbol error
  BEGIN ELF load: /app0/libcordial_guest.so
  PASS DT_NEEDED/import/constructor reentry
  PASS Android ELF load/RELR/constructor/call/unload
  ```

The loader fixture is our own small x86-64 Android ELF, with 16 KiB-compatible
segments, RELR, a constructor and an imported host callback which re-enters
`dlsym`. A separate guest fixture now tests **emulated TLS** through LLVM
compiler-rt. Native ELF TLS is rejected explicitly. Roblox Android 2.742.1059 (3222) has now
been downloaded with Cordial's signature-verifying fetch_probe and inspected
read-only. The client has not been loaded or executed. See
[CLIENT-PREFLIGHT.md](ports/orbis/CLIENT-PREFLIGHT.md).
No physical PS4, login, game, network or audio result exists. Our own NDK GLES
fixture now draws and reads back GPU pixels in shadPS4; this is not Roblox rendering.

The emulator reports guest `exit(0)` through its fatal-error path and may keep a
dialogue open. The runner verifies PASS plus the explicit exit-zero record before
terminating its own process group. JSON records `observed_before_cleanup: true`
and `emulator_exit: -15`; that is supervised cleanup, not a clean emulator exit.
This emulator also calls unresolved `_fcntl` and `writev` stubs during the loader
probe. The observed ELF calculation passes, but descriptor flags and diagnostic
output through those functions have **not** been validated.

## Process identity and ownership boundary — current verified milestone

getuid/geteuid/getpid/getppid now use typed native exports with 32-bit scalar ABI
checks, guest errno preservation and isolated native errno. These entries are
present in the installed libkernel export library. fchown has an explicit error
boundary: the installed SDK and generic syscall objects return -1/ENOSYS (78),
and the adapter translates this to Android ENOSYS (38), not success. Native
ownership changes remain unsupported; whether the client tolerates this error
has not yet been observed. No ownership registry or raw syscall was introduced.

Host: 25/25 pass. NDK fixtures test current-owner/-1 sentinel requests on the
host; Orbis requires ENOSYS for valid and invalid descriptors without metadata
change. Returning unconditional fchown success fails case 153; restored code
passes (build/owner-negative-success.log). Getter calls match native values,
repeat consistently and preserve errno; new files report the effective UID.

The Linux runner independently captures /proc UID/eUID/PID/PPID for the exact
emulator executable descended from its own xvfb-run process. Wrong/missing or
duplicate identity data rejects the result, including guest PASS plus exit(0).
Oracle controls: build/owner-identity-controls.log. The same-artifact prepatch
run printed PASS but failed this independent check:
build/orbis-loader/emulator-runs/run-45dm4j5l/results.json
Its binary is retained at build/emulator-fd-build/shadps4-before-identity.
The old model had virtual UID 1/PID 0xBAD1 and missing geteuid/getppid imports.
The separate test patch uses host UID/eUID/parent PID, copies actual stat UID/GID,
and changes shared GLOBAL_PID on POSIX so all existing PID validation sites agree.
The existing getpid registration remains in pthread.cpp. Initial duplicate
getpid linkage was corrected by using this shared source, not a second handler.
This is the host-backed test model, not a claim about physical PS4 identity.

All 16 selected native probes pass, including loader/TLS, assets and GLES/EGL.
Descriptor core passes twice with different observed host PIDs and exact identity
matches, plus the separate read-only run:
- build/orbis-loader/emulator-runs/run-79i8iz2j/results.json
- build/orbis-loader/emulator-runs/run-6nfout6y/results.json
- build/orbis-loader/emulator-runs/run-ain0v4n6/results.json

Artifact hashes match executed reports. Guest PASS and exit(0) precede supervised
-15 cleanup; the independent identity check is additionally required. See
verification.json:process_identity/ownership_boundary and runtime/IDENTITY.md.
The cumulative GPL patch now also changes kernel/process.cpp and
kernel/threads/pthread.h, besides the earlier three files. Original sibling
emulator repositories remain untouched. No build is pending.

Client relocation now stops at **mmap**:
build/orbis-loader/emulator-runs/run-2zm0lrn0/results.json
Next: implement a general Android mapping boundary with native flag translation,
16KiB page semantics, anonymous mappings and tested file/shared behavior as
supported. Do not relabel the loader's private eager-copy mapper as general mmap.
Inspect existing ports/orbis/linker/io.c and VM evidence first. Constructors,
JNI_OnLoad, login, gameplay and physical PS4 remain unverified; native ownership
changes remain a separate capability gap.

## Permission changes — preceding milestone

chmod/fchmod now call typed sceKernelChmod/sceKernelFchmod on Orbis, translating
kernel errors and preserving native errno. Android mode bits are masked to
07777; relative chmod uses the shared directory resolver. Host: 25/25 pass.
NDK tests verify EBADF/ENOENT, mode readback via stat/fstat, executable-access
changes, directory mode/restoration, and fchmod through a read-only descriptor
after unlink with size retained. Forcing mode 0600 fails case 58; restoration
passes (build/chmod-negative-mode.log). Special bits/ACLs/ownership are untested.

The old emulator fails the exact final artifacts at invalid-fd fchmod:
build/orbis-loader/emulator-runs/run-6aqs3dh8/results.json
Its executable is retained at build/emulator-fd-build/shadps4-before-chmod.
The GPL test-tool patch uses real host chmod/fchmod, checks read-only mounts and
limits pathname mutation to host-backed mounts. Host-backed stat and regular
host-file fstat now copy actual mode/size/blocks/times; fstat uses the descriptor
and remains valid after unlink. IDs/link counts and non-host metadata remain
incomplete. Unsupported backends/descriptors and Windows mutation fail explicitly.
Only fs.h, kernel/file_system.cpp and kernel/kernel.cpp differ from pinned
shadPS4 e3ce810. Patch, license and reproduction steps: ports/orbis/emulator/.

All 16 selected native probes pass, including loader/TLS, assets, GLES/EGL and
runtime regressions. Descriptor core passes twice, plus the separate EBADF case:
- build/orbis-loader/emulator-runs/run-r1vqc2k_/results.json
- build/orbis-loader/emulator-runs/run-amie7rba/results.json
- build/orbis-loader/emulator-runs/run-elzo39t7/results.json

Changed artifact hashes match successful execution reports. Guest PASS and
exit(0) precede supervised -15 cleanup. Binary/patch hashes and same-artifact
prepatch failure are recorded in verification.json:permissions.

Client relocation now stops at **fchown**:
build/orbis-loader/emulator-runs/run-ngm5stnc/results.json
The installed libkernel stub library has no chown/fchown export or declared
sceKernelFchown. The SDK's own fchown object returns -1 and native ENOSYS (78),
confirmed in build/chmod-next-fchown-sdk.o. Next: establish the correct ownership
API boundary; do not replace this known failure with synthetic success or claim
that forwarding the SDK stub implements ownership changes. Constructors,
JNI_OnLoad, login, gameplay and physical PS4 remain unverified.

## Descriptor control — preceding milestone

fcntl now supports F_GETFD/F_SETFD/F_GETFL/F_SETFL with typed integer varargs,
Android/native status flag translation and preserved native errno. APPEND and
NONBLOCK are mutable; other native flags ignored by Linux F_SETFL are preserved.
Unsupported commands/mutable requests return ENOTSUP. The host syscall trace
showed Linux F_GETFL returning O_LARGEFILE despite glibc's zero macro; the host
path now handles that kernel bit independently from Orbis constants.

NDK tests cover invalid/closed-fd EBADF, access modes, initial CLOEXEC/NONBLOCK,
flag set/clear/readback and actual writes with append toggled on and off, including
a file initially opened with append. Removing append translation fails case 104;
restoration passes (build/fcntl-negative-append.log). Host: 25/25 pass.

The prior emulator returned success for fcntl(-1,F_GETFL). Its exact final-probe
failure is build/orbis-loader/emulator-runs/run-4ewb1g8d/results.json.
Its binary is preserved at build/emulator-fd-build/shadps4-before-fcntl.
The GPL patch now registers fcntl/_fcntl/sceKernelFcntl and uses real host fcntl
for regular host-backed files. Open applies CLOEXEC/NONBLOCK; append is controlled
by the descriptor rather than immutable fopen(a) mode. Guest access mode is
retained separately because host stdio can open writable guest files with r+b.
Unsupported descriptor kinds and Windows control return ENOTSUP, not success.
Sources at pinned e3ce810: only fs.h, kernel/file_system.cpp and kernel/kernel.cpp
differ. Patch/license/reproduction remain in ports/orbis/emulator/.

All 16 selected native probes pass with the updated emulator, including loader,
TLS, asset audit, GLES/EGL readbacks and runtime regressions. Descriptor core
passes twice with identical artifacts, plus the separate read-only error case:
- build/orbis-loader/emulator-runs/run-vl7h42ud/results.json
- build/orbis-loader/emulator-runs/run-o10vnfdg/results.json
- build/orbis-loader/emulator-runs/run-svcyld6m/results.json

Guest PASS and exit(0) precede supervised -15 cleanup. Artifact and emulator
hashes, same-artifact baseline failure and patch hash are recorded under
verification.json:descriptor_control. Actual exec inheritance, nonblocking waits,
locks, duplication, pipes/sockets/devices and physical PS4 remain unverified.

Client relocation now stops at **fchmod**:
build/orbis-loader/emulator-runs/run-wt1fyzsn/results.json
The SDK declares sceKernelFchmod/sceKernelChmod; the pinned emulator has no
implementation in file_system.cpp. Next: map permission operations with exact
errors and verify observable permissions, respecting known synthetic emulator
stat metadata. Constructors, JNI_OnLoad, login and gameplay have not run.

## File metadata — preceding milestone

stat and fstat now convert PS4 kernel metadata through the SDK layout into the
144-byte Android x86-64 structure. The kernel's 16-bit mode differs from the
SDK's 32-bit mode: io.c shares its existing fstat field conversion with a new
sceKernelStat wrapper. Working-directory bootstrap validation uses that wrapper
as well. Relative stat paths use the existing guest directory resolver.

The NDK fixture independently asserts its own structure size, alignment and
field offsets. Distinct seeded values test IDs, mode, link count, >32-bit sizes
and blocks, negative/post-2038 timestamps, nanoseconds and zero padding.
Truncating link count to 8 bits fails layout case 15; restoration passes
(build/stat-negative-links.log). Actual file tests cover sparse sizes above 8GiB,
file/directory types, relative paths, stat/fstat mtime agreement, unchanged file
position, ENOENT/EBADF and unchanged failure output/canaries. Host: 25/25 pass.

Sixteen changed native probe binaries were run successfully, including loader,
TLS, asset audit, GLES/EGL readbacks and the existing runtime regressions.
Descriptor/stat core passed twice, plus the separate EBADF test:
- build/orbis-loader/emulator-runs/run-0tij337z/results.json
- build/orbis-loader/emulator-runs/run-f1bnkusk/results.json
- build/orbis-loader/emulator-runs/run-gowbuixw/results.json

All changed recorded artifacts match executed report hashes. Native PASS and
exit(0) were observed before supervised -15 cleanup. The emulator synthesises
some IDs, link counts, permissions and block counts; these tests do not establish
that metadata's physical correctness. The typed conversion is separately checked
with seeded values. See ports/orbis/runtime/STAT.md and verification.json:file_metadata.

Client loading now stops at **fcntl**:
build/orbis-loader/emulator-runs/run-ynczzo_w/results.json
Constructors, JNI_OnLoad, login, gameplay and physical PS4 remain unverified.
Next: implement Android fcntl command/flag translation with exact native error
semantics. The existing loader-only wrapper covers four commands but is not a
general Android fcntl adapter. Pinned emulator kernel sources lack a registered
fcntl implementation, so test its native behavior before relying on HLE results.
lstat remains separate: SDK libc routes through Linux-style fstatat constants,
while libkernel separately exports lstat; do not forward blindly.

## Working directory — preceding milestone

getcwd now reports the same runtime-owned initial directory used by open/access/
mkdir/rmdir/unlink/rename/fopen. The native default is /app0; the NDK test selects
/data, and the host test selects its own temporary directory. Bootstrap can set
a canonical absolute existing directory once, before guest path operations.
Later reconfiguration fails with EBUSY. No guest chdir/fchdir export is added.
Native SDK getcwd was verified to return ENOSYS; it is not used for Orbis.

Buffer tests cover EINVAL, ERANGE without writes, exact allocation size,
getcwd(NULL,0), getcwd(NULL,size), and release through the errno-preserving free
export. Relative descriptor operations and fopen read the same files as absolute
paths. Empty-path ENOENT is retained; symlink/dot components are left to the
native filesystem. Host 25/25 pass (build/cwd-host-tests.log). A negative control
bypassing relative fopen resolution fails case 64; restored code passes.

Final native descriptor core passes twice, plus the separate EBADF test:
- build/orbis-loader/emulator-runs/run-g58g0bvz/results.json
- build/orbis-loader/emulator-runs/run-smfg7hu6/results.json
- build/orbis-loader/emulator-runs/run-mx7drijs/results.json
Nine affected existing PS4 probes also pass in the patched emulator. Exact hashes
match execution reports in verification.json. Guest PASS plus exit(0) precedes
supervised -15 cleanup; physical PS4 is still untested. The /app0 default itself
is not independently exercised by the configured-directory fixture.

The current client diagnostic stops at **stat** (report:
build/orbis-loader/emulator-runs/run-utl35kvj/results.json).
The earlier discovery run-pz0b64o3 observed the same missing symbol before the
guard was updated. Constructors/JNI_OnLoad/login/gameplay have not run.
Next: map native stat/fstat/lstat structures into the Android x86-64 ABI and
route their pathname variants through the shared working-directory resolver.
Remaining ownership and namespace limits are explicit in runtime/PATHS.md.

## Descriptor and path adapter — preceding milestone

Fourteen typed exports now provide open/access/close/read/write/lseek/pread/pwrite/
ftruncate/fsync/unlink/rename/mkdir/rmdir. Android flags and errno are translated;
64-bit offsets and native errno are preserved. Unknown open bits return ENOTSUP.
The NDK fixture checks binary I/O, sparse offsets above 8GiB, append/truncate,
positioned I/O, stdio descriptor ownership, access modes and exact path errors.
Host: 25/25 pass (build/fd-host-tests.log). Removing O_APPEND translation fails
case 44; restored implementation passes (build/fd-negative-append.log).

Native core passes twice with identical test and emulator hashes:
- build/orbis-loader/emulator-runs/run-gigys1_j/results.json
- build/orbis-loader/emulator-runs/run-nvn92ar1/results.json
Separate read-only write requires EBADF and passes:
- build/orbis-loader/emulator-runs/run-_bds1mvw/results.json
Guest PASS and explicit exit(0) were observed before supervised emulator cleanup;
-15 is cleanup status, not a normal emulator exit. No physical-console claim.
Nine affected existing probes also pass; current_probe_reports in verification.json
records each exact execution and all changed artifact hashes were matched to it.
Client report run-zb0gz31k now stops at **getcwd**, without executing constructors.

The original emulator fails the same final artifacts: run-ueplrnv6 at access on
a missing path (case 14), run-gbjvym8l at read-only write (-1, native errno=0;
guest EIO instead of EBADF). Earlier reports run-mi22l2g1 and run-hvxrkesv
showed recursive nonempty rmdir and successful nonexistent unlink respectively.
No test expectation was relaxed and no production success stub was introduced.

Separate verification emulator: build/emulator-fd-build/shadps4, built from
build/emulator-fd-source at e3ce810f3a653f43ac64ebab63023de281a4103a.
Patch/license/reproduction steps: ports/orbis/emulator/. The patch fixes Linux
write errors, atomic rmdir/unlink, access registration/modes and ENOTEMPTY
translation. First patched run-rw2ypx64 still failed case 54 because the existing
host-to-Orbis errno conversion lacked ENOTEMPTY; adding that conversion made the
same fixture pass. Emulator and patch hashes are recorded in verification.json.
Existing sibling emulator repos and original AppImage were not modified.
The full build completed; no build is pending. Configuration: Release/Ninja,
ENABLE_DISCORD_RPC/UPDATER/TESTS=OFF. Local submodules match their pinned commits;
optional Apple mesa-kosmickrisp is uninitialized. Recovered upstream blobs were
checked against Git object SHA-1. Linux tests do not validate Windows behavior.

Next: implement coherent working-directory/path behavior for getcwd. The SDK's
own getcwd object (build/fd-getcwd-sdk.o) returns null and ENOSYS for ordinary
calls; it cannot supply a working implementation through direct forwarding.
Do not hardcode a successful directory string disconnected from relative file
operations. Physical PS4, client constructors, JNI_OnLoad, login and gameplay
remain unverified. Detailed limitations: runtime/DESCRIPTORS.md.

## Global stack protector (previous committed milestone)

The imported guard/failure symbols now have an adapter-owned, once-initialized
64-bit global guard and native abort path. Orbis uses sceRandomGetRandomNumber;
host uses getentropy, with no fixed/address-derived fallback. Native errno is
preserved. Real NDK compiler-protected calls pass, and corrupted guard frames
abort with SIGABRT on host. Disabling compiler protection fails the control.
See runtime/STACK.md and verification.json for full scope/evidence.
Native corruption reaches the handler, but emulator raise() stubs prevent a
verified SIGABRT result; its negative report is not a normal PASS. shadPS4's
random-service implementation uses rand(), so entropy quality is NOT proven.
Android TLS guard integration, physical PS4 and gameplay remain unverified.
Client relocation advances to **close**. Next: port file-descriptor APIs using
existing loader/stdio ABI conversions, with NDK ownership/error/offset tests;
keep Android flags/layouts separate from native ones.

## Environment data and IPv6 loopback (historical)

getenv and the real writable environ pointer slot now share native process
state with tzset and getopt. The NDK fixture replaces/restores its own vector,
checks lookup pointer identity, mutation, TZ and POSIXLY_CORRECT integration,
and preserves native/guest errno. A detached environ slot fails the control.
The imported in6addr_loopback is sixteen aligned bytes ending in 1; a wrong
first byte fails the NDK address test. No sockets/networking are implied.
Client relocation now stops at **__stack_chk_guard**, before constructors.
Next: implement a real stack-protector guard/failure path and test actual
compiler-generated protected code and corruption rejection, not a fake guard.
SDK libc.a contains __stack_chk_guard/__stack_chk_fail and a strong __init_ssp
in __stack_chk_fail.lo, plus a weak __init_ssp in __libc_start_main.lo (nm
inspection only). Initialization and native/global/TLS guard behavior still
need measurement before exporting any of those symbols.
See runtime/ENVIRONMENT.md and verification.json. One initial emulator run
segfaulted during later thread tests; same-binary retry passed. The failure
is retained and its cause is not established. Physical PS4 remains untested.

## Calendar and timezone ABI (historical)

Nine calendar functions plus tzname/timezone/daylight now use native calendar
state through checked Android x86-64 layouts. Wrappers isolate errno, translate
overflow and provide separate gmtime/localtime static buffers with Android UTC
spelling. NDK tests cover UTC/DST/reset, epoch/leap/2038, normalization, exact
spring transition, formatting bounds and data canaries. Removing tzset fails
the data-state negative control. See runtime/CALENDAR.md and verification.json.
Client relocation advances to **environ**; no constructors or JNI_OnLoad ran.
Next: implement coherent Android environment APIs and environ data, including
how TZ/POSIXLY_CORRECT reach these native calendar/parser implementations.
strftime_l still needs compatible locale handles. Physical PS4, login and
Roblox gameplay remain unverified.

## Android getopt state and parser (historical)

The imported getopt_long/optarg/optind now use Bionic's BSD/ISC implementation,
with isolated writable Android globals and scanning state. All parser state
exports plus getopt_long_only are available. NDK tests check parser behavior,
argument permutation, resets, data bindings and pointer-output canaries;
a deliberate native optind binding fails the isolation control. See
ports/orbis/runtime/GETOPT.md and verification.json for evidence and limits.
Client relocation advances to **tzname**, before constructors/JNI_OnLoad.
Next: audit Android time-zone globals and time APIs together. Do not substitute
an arbitrary timezone pointer merely to satisfy relocation. No physical PS4,
login or gameplay result exists.

## Powers, roots and nextafter (historical)

Twelve float/double imports now have errno-preserving adapters with scoped
gradual underflow. NDK tests cover values, special cases and exact nextafter/
subnormal bits on four workers; native tests cover exception flags. See
ports/orbis/runtime/POWER.md and verification.json for evidence and limits.
Client relocation advances from exp to **optarg**. Constructors, JNI_OnLoad,
login and gameplay have not run. powl/fmal still need binary128 support.
Next: implement Android getopt state and parsing together with real NDK tests;
do not forward host globals or merely satisfy optarg with an unrelated slot.

## Math errno correction and IPv6 address constant (historical)

The old EDOM/ERANGE injection in fourteen log/inverse-domain/remainder wrappers
has been removed after source audit. Guest and native errno are preserved;
native checks verify invalid-operation flags for all fourteen functions and
pole flags for six logarithms. Scoped gradual underflow is now used there too.
NDK workers verify minimum subnormal values/bit patterns. Reintroducing the old
policy fails worker case 13. Older passing errno-injection tests are explicitly
superseded and must not be cited as Android compatibility evidence.

The libc provider now supplies the 16-byte, four-byte-aligned in6addr_any object.
NDK type/byte/canary/macro checks pass; a corrupted byte fails memory case 501.
This adds no socket or network functionality. See runtime/MATH-POLICY.md under
ports/orbis for source revisions, rationale and scope.

Client relocation now refuses **exp**. Constructors, JNI_OnLoad and gameplay
have not run; physical PS4 is untested. Next: add the remaining exponential/
power/root libm operations with source-backed errno, fenv and ABI tests, then
continue the actual client dependency walk. General guest FP policy, full Android
signal/network support and binary128 long-double math remain open.

## Trigonometric and hyperbolic functions (previous milestone)

Eighteen imported functions now have real native implementations with Android
ABI fixtures, independent high-precision reference values, quadrant/sign tests,
subnormal bit checks and paired-output canaries. All new wrappers preserve errno
and native FP controls while retaining exception flags. Four guest workers run
the checks. See ports/orbis/runtime/TRIG.md for source revisions and limits.

Client relocation now refuses **in6addr_any**, after passing the trig group.
No constructors/JNI_OnLoad/gameplay ran. Native and host checks are recorded in
verification.json; physical PS4 remains untested.

Source review also exposes an older policy inconsistency: the log/inverse-domain/
remainder wrappers inject EDOM/ERANGE, while the reviewed Android math sources do
not and NDK r30 advertises MATH_ERREXCEPT. Prior tests prove the chosen wrapper
behavior, not exact Android parity. Next: correct/audit that policy against
pinned source, then implement the missing IPv6 address constant and continue
the real-client dependency walk. General networking is not implied by an address
constant, and general guest-thread floating-point policy remains outstanding.

## Android nonlocal jumps (previous milestone)

The shared jump provider implements setjmp/_setjmp/sigsetjmp and the three
longjmp variants with an original x86-64 register boundary. Android's 88-byte
jmp_buf holds registers, caller stack/PC, mask flag and 16 native mask bytes;
no native SDK jmp_buf is copied into guest storage. See runtime/JUMPS.md under
ports/orbis. Mask failures or unrepresentable native mask tails fail closed.

NDK guests verify deep/nested jumps, zero/positive/negative values, canaries,
errno, six callee-saved registers and saved/unsaved masks. Native mask readback
passes independently. Two final emulator jump runs pass; separate disabled-R14
and disabled-mask controls fail. Host CTest has 21 passing tests. Signal delivery,
Android signal-number translation, concurrent jumping threads and physical PS4
remain unverified. No pthread_sigmask guest export was added.

The official client's relocation now refuses **atan**, after passing longjmp.
No constructors, JNI_OnLoad, login or gameplay ran. Next: expand the missing
trigonometric libm surface with Android ABI, errno and floating-point tests;
then continue the measured loader walk. Exact report hashes are in verification.json.

## Legacy Android standard streams (previous milestone)

The libc stdio provider now exposes __sF as three 152-byte, aligned opaque
identities, shared with the API23+ stdin/stdout/stderr pointer slots. Every
FILE-taking wrapper maps these identities to native standard streams; fopen/
fdopen handles remain native. Direct historical private FILE-field access and
inlined stdio internals are unsupported. See ports/orbis/runtime/STDIO.md.

Separate API21 and API26 NDK guests verify identity, descriptors, input pushback,
output calls, error flags/errno, file IO and descriptor ownership. Host stdout
bytes are independently read back. Native freopen(stdout) failed, so Orbis uses
standard-stream call/descriptor checks and regular-file readback instead; it
does not claim exact native console-output bytes. Wrong stdout mapping fails.

Client relocation now refuses **longjmp**, after passing __sF. No constructors
or JNI_OnLoad ran. Next: inspect Android/native jmp_buf, register and verify
nonlocal jumps with real guest callers; never wrap setjmp in a returning C++
frame or pass Android jump buffers unchecked to native libc. Physical PS4 and
Roblox gameplay remain unverified. Exact evidence is in verification.json.

## Android binary scaling (previous milestone)

ldexp (libc) and ldexpf (libm) now preserve Android/native errno and support
normal/subnormal scaling, extreme exponents and signed special values. Native
threads were observed with DAZ/FTZ enabled, which made minimum-subnormal inputs
behave as zero. The two wrappers now temporarily request gradual underflow,
retain rounding direction and restore controls with merged sticky flags. Native
control tests cover four rounding modes. See runtime/SCALING.md under ports/orbis.
General guest-thread floating-point entry policy is still outstanding.

The client relocation now reaches **__sF**, Android's legacy standard-stream
array, before any constructors. Current stdio accepts opaque native FILE pointers
and API23+ stream pointer slots; it does not yet translate legacy FILE objects.
Next: implement a validated legacy stream boundary using NDK bits/struct_file.h,
not a pointer array pretending to be __sF. Physical PS4 and gameplay remain untested.

## Native H.264 MediaCodec (previous milestone)

The NDK byte-buffer MediaCodec adapter now passes host and native emulator tests:
exact YUV/PTS for two original frames, EOS, format metadata, flush, stop/configure/
restart, lease invalidation and timed input exhaustion. A deliberately corrupted
luma byte fails guest line 41. Two runs of the final native binary pass. Native
libc++ timed waits failed on ETIMEDOUT; the adapter uses native pthread waits.
See ports/orbis/codec/README.md for limits, fixture provenance and test commands.

The real client now links past its 14 MediaCodec imports and refuses **ldexp**.
No constructors, JNI_OnLoad, login or gameplay ran. Next: implement and NDK-test
the missing libm operations, then continue the measured relocation walk. Codec
surface rendering, encoding, other MIME types and concurrency are not verified.
Host CTest: 19/19 passing. No physical PS4 or package delivery evidence exists.
Exact reports and dependency hashes are in ports/orbis/verification.json.

## MediaFormat key data symbols (previous milestone)

Ten Android metadata key pointer slots are now exported, alongside the nine
MediaFormat operations. Values were verified against pinned AOSP source. The
NDK guest checks exact text and literal-key roundtrips, then all previous typed
metadata tests. Host and two native emulator runs pass; a wrong interval key
fails guest case 13. See runtime/MEDIA-KEYS.md and verification.json.

The current native client refusal is AMediaCodec_delete, before constructors.
All 14 imported codec functions remain absent: metadata is not video decoding.
The base host-provider inventory is refreshed to 136/576 matched names and
excludes the separate stdio/native graphics tables. No client start, gameplay or
physical-console result exists. Next: codec availability/lifecycle and its native
backend, plus the remaining libc/JNI/Android window requirements.

## Stdio and native initialised data (previous milestone)

The client now registers 25 stdio exports (22 functions plus three data pointer
slots). Host/NDK and Orbis validate streams, binary files, 64-bit seeks, EOF/error
state, fdopen ownership and errno isolation. Formatted/wide stdio remains absent.
The new exact refusal is AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, before constructors.

The SDK link script left .data.* as orphan sections: the packaged stdio probe
observed native stdin/stdout/stderr descriptors 0/0/0 despite correct ELF values.
A generated local link script folds those sections into .data; descriptors become
0/1/2. SDK files are untouched; all native eboots changed and have regression
reports. SDK fwrite also omitted errno for read-only streams; a hash-gated native
flag check restores EBADF. Pre-fix controls fail cases 2 and 19 respectively.
See runtime/STDIO.md and verification.json for exact evidence and scope.

An interrupted batch initially lost its final JSON and an asset attempt did not
reach its guest log. No process remained live; separate verification continued.
The runner now atomically checkpoints each completed probe. Asset retry passes
all 596 files. No physical PS4, actual client startup or gameplay result exists.

## Client dependency walk completed; first missing symbol (previous milestone)

The inspected APK has zero static OpenSLES imports, confirmed from its actual
ELF dynamic symbols and preflight inventory. Its dependency is now registered
without audio exports; slCreateEngine lookup explicitly fails with a consumed,
resettable dlerror. This is not an audio implementation and differs from the
older client described by upstream native/opensles.cpp comments.

The native-graphics client diagnostic now passes all ten DT_NEEDED dependencies
and refuses relocation of the data symbol stderr. No client constructors ran.
Host still lacks GLES and stops there. The exact Orbis diagnostic now requires
the stderr refusal rather than accepting any missing symbol. Next: Bionic stdio
ABI and stream data, then remaining imported functions; preserve the loader's
failure until these are implemented and tested. Audio/Android window/JNI work
remains required. No physical PS4 or actual Roblox start.

## Native EGL lifecycle and client registration (previous milestone)

The optional native EGL bridge now creates/binds a real context/window owner,
presents via PS4GL, defers current-object deletion, resets resources/state for a
fresh context and terminates after unbinding. Native keys isolate EGL errors;
a wrong render thread is explicitly rejected. The NDK fixture verifies FBO
pixels, two native presentations, proc-address invocation, config selection,
invalid operations and context recreation. Two final emulator runs pass;
no-present and no-reset controls fail. The ordinary GL fixture and 16 host tests
also pass. See graphics/EGL.md and verification.json: native_egl.

The real-client Orbis diagnostic registers EGL/GLES and now stops at
libOpenSLES.so before constructors. The EGL window token is still a native test
owner, not Android ANativeWindow/JNI integration. Only one owner thread/context/
window is supported; pbuffer/shared contexts/ES3 remain refused. No physical PS4
or actual Roblox startup. Next: OpenSLES dependency/provider and Android window/
JNI lifecycle, alongside remaining GLES functionality.

## Native GLES registered for the client (previous milestone)

The optional Orbis graphics build now shares one real 135-entry GL export table
between gl_probe and client_probe. The latter initialises native graphics,
registers libGLESv2.so, checks that glGenRenderbuffers still fails lookup, and
attempts the local official client. Two emulator runs now refuse libEGL.so
before constructors. Disabling registration restores the libGLESv2.so refusal.
The GPU fixture passes using the same shared table. Host remains without native
GLES and still refuses libGLESv2.so; all 16 host CTests pass. Exact artifact/report
bindings: verification.json native_gles_client_provider. No client start or
physical test. Next: EGL lifecycle/surfaces and remaining GLES semantics.

## GLES linked-uniform reflection

The bridge now implements glGetActiveUniform plus active-uniform count and
maximum-name-length program queries from linked PS4GL metadata. The NDK guest
verifies mat4/vec4/float-array types, names/locations, lengths, truncation,
zero-capacity buffers and invalid requests, then uploads the matrix/array and
renders the same verified pixels. Two final emulator runs pass. Forcing arrays
to report size 1 fails guest case 21. Reports: gles_uniform_reflection in
verification.json. Imported PS4GL files remain unchanged.

This is bounded by the existing translator/reflection types; general GLSL
reflection, inactive-uniform elimination and every sampler type are not proven.
Polygon offset is still absent: the imported backend stores its enable flag but
does not wire it into pipeline depth bias. EGL/client startup are still pending.

## GLES float adapters

Three missing direct client entry points now reuse PS4GL state: glClearDepthf,
glTexParameterf and glTexParameterfv. The depth-clear float query is added at
the bridge. Two NDK/emulator runs pass depth clamp/fraction, invalid float enum,
native stored texture/depth state and the existing two-frame pixel checks.
Two omitted-call controls fail (depth case 14 and native wrap state). See
verification.json: gles_float_adapters. Imported sources remain unchanged.
Ten of the original 13 missing GL functions and all EGL integration remain;
no client startup or physical-console result is established.

## NDK GLES to native GPU integration

The pinned MIT PS4GL core, Vulkan backend and frame/display owners are now copied
into this repo (27 source/license files total, all provenance hashes unchanged).
`gl_probe` creates the native 1280x720 display and a single context on its main
thread, then loads an actual NDK ELF against real GL entry points. The guest
compiles GLES100 shaders, binds attribute 3, uploads vertices, draws into a 16x16
RGBA8 texture FBO and reads back two frames. Native glReadPixels submission/wait
bridges the inherited backend's completed-frame requirement.

Orbis/shadPS4 passes twice (`run-miro4hiy`, `run-t5kcd53y`): center red then green,
corner blue both times, all alpha 255 and intact output canaries. The complete
shader path uses runtime glslang -> SPIR-V -> native PSBC/GCN, not a canned shader
success. Suppressing drawing fails guest case 8; retaining the first frame color
fails case 9. All 16 host tests still pass.

GPU readback requires pinned shadPS4 `GPU.readbacks_mode=2`, matching the original
ScummVM runner. Default-mode readback failed; adding presentation alone did not
fix it. The runner now sets/records precise mode only for gl_probe. This is an
emulator setting, not a physical-PS4 compatibility workaround. No physical test.

Build is still optional via CORDIAL_SCUMMVM_ROOT and reuses existing native
Vulkan/OpenGNM/privately-renamed PSBC archives, with hashes in verification.json.
No sibling checkout/build was changed. EGL/context lifecycle, multiple guest
threads, remaining GLES interfaces and actual Roblox startup remain incomplete;
the native provider is now shared with client_probe (latest milestone above).
Next: EGL/context adapter and required depth/texture/uniform behavior.

## Reuse existing PS4 graphics repositories (previous milestone)

User explicitly directed an audit of all their GitHub repositories. All 97 were
inventoried: 95 complete nonempty trees, two empty, zero truncated. Detailed
candidate matrix and limitations: `ports/orbis/graphics/REUSE.md`; pinned GitHub
and local revisions: `graphics/reuse-audit.json`. Raw trees stay ignored.

The primary graphics candidate is the existing ScummVM PS4GL -> custom native
Vulkan -> OpenGNM/PSBC stack, with driver features/probes from UT99, Doom3, Halo
and Sonic. AvP and Descent already reuse that family. Do not continue assuming
there is no reusable native Vulkan stack or that software Mesa is the default.
ScummVM has 61/74 direct GL procedure-name matches; 13 missing GL functions and
17 EGL functions remain, plus full semantics/shader/depth/presentation work.

The MIT compiler wrapper/legacy translator is imported from exact Git revision
e588202f229e2ba91a6d7c050cfcbdb5b6782e9d. Selected files match both local bytes
and the GitHub revision; unrelated dirty sibling files were preserved. Optional
`CORDIAL_SCUMMVM_ROOT` links the existing pinned glslang compiler artifacts.
Source-to-SPIR-V compilation of our GLES100 pair passes host and Orbis
(`run-olwrxzpf`), including explicit attribute bindings, syntax/link rejection
and two initialize/finalize rounds. Host SPIR-V validates; ignoring bindings
fails the negative control. Sixteen host tests pass. Compiler is single-owner.
No PSBC/GPU draw/EGL/client or physical-console result exists from this probe.
Next: integrate PS4GL/native Vulkan and verify an NDK GLES draw by pixel readback.

## Media format metadata and OpenMAXAL dependency (previous milestone)

Nine AMediaFormat exports now store typed int32/float/string/buffer metadata,
copy caller inputs, replace types and preserve output buffers when a getter
fails. Description text is human-readable, not byte-identical Android output.
The actual client diagnostic registers this partial provider; no AMediaCodec
functions are exported and no decoding/encoding is claimed.

Fifteen host tests pass (`build/media-host-test.log`), and the Orbis media probe
passes `run-i23lgocc`. Removing type checking fails guest case 5; removing buffer
copying fails case 6. Concurrent mutation of one format is not tested.

OpenMAXAL follows upstream's explicit EMPTY_LIBRARIES policy. It contributes no
static imports in this inspected client; runtime xaCreateEngine lookup is tested
and remains unavailable. This satisfies dependency discovery without providing
media functions. At that milestone the client refused **libGLESv2.so** on host and Orbis
(`run-gb3amld5`), still before client constructors/JNI_OnLoad. Name inventory is
126 matched / 450 absent. Graphics/EGL, codecs, audio, remaining libc and JNI
lifecycle are still required. Next priority: the real GLES implementation and
its shader/presentation requirements, alongside missing runtime interfaces.

## Actual APK resource readback (previous milestone)

All 596 assets in the locally downloaded Roblox APK pass independent readback
on the host and Orbis (`run-ik4p0pqf`): 87,090,374 uncompressed bytes, 393 stored
and 203 deflated entries; largest asset 18,893,799 bytes. Python zipfile generates
the lengths/CRC manifest; an NDK guest obtains each asset through AAsset APIs and
computes a separate bitwise CRC. Actual APK and manifest stay ignored/local.

Fourteen host tests pass. The new own-data test covers binary, UTF-8 filenames,
empty data and rejects deliberately wrong CRC, length and missing name. This is
asset API readback, not execution of libroblox.so, JNI startup, renderer or game.
Emulator runner requires explicit --probe asset_audit --client-apk; neither real
APK nor real client ELF is staged in default runs. Current next major work is
remaining media/libc APIs, guest memory mapping, JNI startup and graphics.

## Existing libdl verified through an Android guest (previous milestone)

The loader's init() already registers Bionic libdl. Do not register a second
libdl: it shadows test intent while imports continue resolving the first one.
`dl_probe` inventories and address-checks the existing six client-used exports,
then calls them from an NDK ELF. It covers self-open/refcounts, error consumption,
RTLD_NEXT caller identity, a preceding decoy symbol, dladdr output canaries,
64-byte program-header callback layout, recursive dlsym and callback early stop.

All 13 host tests pass; Orbis `run-41fypmzm` passes. Replacing dlsym in the actual
registered library with a caller-less wrapper fails guest case 4. The initial
negative control modified an unused shadow provider and was inconclusive; that
provider was removed. This is verification of existing functionality, not six
new implementations. Name inventory is now 117 matched / 459 absent. The client
still stops at libOpenMAXAL.so before constructors. Next: audit actual APK asset
readback and tackle the remaining media, libc, JNI and graphics boundaries.

## Android log provider (previous milestone)

Five liblog exports are implemented; four match this client's imports. The log
probe checks NDK integer/double/string variadics and va_list, 128 worker records
plus four exact formatted records, and failure on an invalid output descriptor.
Records are bounded and serialized to a caller-owned fd; buffer/priority ids are
preserved in text. This is not Android logd or its filtering policy. Android
binary128 long-double formatting is not supported by native vsnprintf.

Twelve host tests pass (`build/log-final-host-test.log`), including two fatal
assertions which write exact messages and terminate via SIGABRT. Orbis nonfatal
log probe passes `run-qza85td1`. Disabling output or removing abort both fail
negative controls. Fatal assertions have not been tested on Orbis/physical PS4.

The real client now stops on **libOpenMAXAL.so** (`run-jjyris97`), before any
client constructors. Name inventory: 111 matched / 465 absent. Upstream treats
OpenMAXAL as an empty dependency, and this exact client imports no XA/OpenSL
symbols directly; dynamic lookup and actual audio/media paths still need proper
handling. Next: libdl bridge, media, remaining libc/Android and graphics/JNI.

## Android assets/configuration (previous milestone)

15 Android exports now pass a real NDK guest on host and Orbis: ZIP stored,
deflated, empty and corrupt resources; traversal rejection; independently owned
stored-resource descriptors; configuration snapshots and two-byte locale canaries.
Four native workers perform 32 asset reads each. The APK must stay immutable at
its absolute path. Descriptor opens reopen and compare the requested stored bytes;
this avoids shadPS4's nonfunctional `dup` without claiming it works.

All ten host CTests pass (`build/android-final-host-test.log`). All six Orbis
probes pass in `run-lu581f7g`; final Android rebuild passes `run-prtcuxbf`.
Disabling CRC checking fails the guest test (`build/android-no-crc.log`).
Immutable ZIP metadata uses a 16 KiB private snapshot through overlay patch 0006;
shared writable mappings remain refused. No upstream submodule was edited.

The actual client diagnostic now registers the implemented Android provider and
refuses **liblog.so**, on host and Orbis (`run-vw9vq6as`). No client constructors
or JNI_OnLoad ran. Compiled name coverage is 107/576, with 469 absent; this is not
runtime compatibility. Java AssetManager validation and real-client asset reads
remain separate gates. Next work: liblog, remaining platform dependencies,
libc/Android semantics, JNI startup and a real graphics implementation.

## Real libc dependency and first client load diagnostic (previous milestone)

- Added 22 memory/string/sort/search exports. Own NDK tests cover overlap,
  unsigned byte ordering, string truncation/padding, zero lengths, pointer
  returns, callback sorting/search and canaries; native/guest errno retained.
- Added nine fortify imports: checked memcpy/memmove/memset, strlen/strchr,
  strcpy/strcat and strncpy/strncpy_chk2. Valid boundaries are tested in Orbis;
  nine invalid host subprocess calls must SIGABRT. Removing bounds checking
  fails that test; forcing memcmp equal fails the memory test (build/
  fortify-no-bounds.log and memory-bad-compare.log).
- The NDK guest now depends on real libc.so and libm.so virtual providers.
  libcordial_mutex.so contains only four private probe callbacks, not libc
  substitutes. NDK shared libraries are link-time references only, never staged.
- Nine host CTests pass (build/libc-final-host-test.log). Updated coverage:
  92 of 576 import names matched, 484 missing. No whole-client semantics claim.
- Added optional client_probe and explicit runner --client-library input. The
  official local libroblox.so was passed to the real Bionic loader on host and
  Orbis. Both refuse missing libandroid.so BEFORE client constructors: host log
  build/client-host-load.log, Orbis run-hzpa91w2. The probe's PASS means expected
  refusal with a diagnostic, NOT successful client startup. No JNI_OnLoad ran.
  The client input is staged only on explicit client_probe invocation and remains
  ignored. Runner defaults never copy proprietary assets.
- Ongoing next work: Android resource/configuration backend, then platform/JNI.
  SDK Piglet sample exposes GLES2/EGL but uses precompiled WebKit shaders; its
  presence does not establish runtime compilation of Roblox GLSL. Only the link
  stub libScePigletv2VSH.so is present in the SDK; native module/rendering testing
  still requires further work. Do not equate exported GL names with a renderer.

## Remainder and quotient milestone

- Added fmod/fmodf/remainderf/remquof with native errno preservation and Android
  domain errors for non-NaN infinite numerators or zero denominators. Quiet NaN
  propagates without overwriting guest errno, including mixed NaN/invalid cases.
- NDK tests distinguish truncation from nearest-even remainder, positive and
  negative operands/divisors, negative zero, infinity and NaN. remquof checks
  quotient sign and the three guaranteed low magnitude bits, plus output
  canaries around the four-byte int. It does not require a full quotient value.
  All checks run in four guest errno workers; all four names are real ELF imports.
- Eight host tests pass (build/remainder-host-test.log). Replacing remainderf
  with fmodf fails worker 206 (build/remainder-wrong-rounding.log). Reversing
  quotient sign fails worker 223 (build/remainder-wrong-quotient-sign.log).
  The changed emulator probe is repeated; other probe artifacts are unchanged.
  verification.json retains their earlier evidence under unchanged_probe_reports,
  selecting only the named probe from each multi-probe report.
- Current coverage: 61 matching imports / 515 missing out of 576, including 21
  math exports. No Roblox startup, complete fenv support or physical PS4 claim.

## Additional math domains milestone

- Added log2/log2f/log10/log10f and asin/asinf/acos/acosf. math_wrappers.inc is
  shared by declarations, implementations and exported bindings. All wrappers
  retain native errno and translate domain/pole errors into the guest cell.
  Inverse trig accepts both endpoints of [-1,1]; NaN leaves guest errno intact.
- The NDK fixture exercises float/double values, log bases, exact endpoints,
  immediately adjacent representable inside/outside values, infinities, NaN and
  asin negative zero. It runs in each of four independent errno worker threads.
  Constants are checked to 1e-12 (double) / 2e-6 (float), not bit-identical to
  Android libm. All eight new names were verified as real ELF imports.
- Eight host tests pass (build/math-domains-host-test.log). Deliberately rejecting
  interval endpoints fails worker code 48 (build/math-reject-endpoints.log).
  Forwarding log2 to natural log fails code 45 (build/math-wrong-log-base.log).
  Final emulator results/hashes are in ports/orbis/verification.json.
- Compiled-table coverage now matches 57 client import names, with 519 missing
  of 576. There are 17 math exports. This measures names, not complete semantics
  or startup readiness. Floating flags/modes, signalling NaNs and subnormal
  accuracy remain unverified; long double is still unsupported.

## Native-thread allocator locking milestone

- Runtime measurement confirmed the suspected mismatch: run-jf4v0xrx reported
  four live scePthreadCreate workers with __libc state can_thread=0, threaded=0,
  threads_minus_1=0. The installed SDK __lock and allocator consult the fourth
  word and skip locking at zero. Evidence: build/allocator-sdk-disassembly.log.
- Added a concurrent allocation stress phase to TLS probe: four workers, 64
  rounds each, eight live calloc blocks per round, varying sizes, realloc to
  double capacity, byte checks and free. Without the fix run-1k3f4krj crashed
  (emulator exit 133). The first constructor-priority attempt also failed in
  run-agedvko9: SDK link.x collects .init_array but not .init_array.101.
- runtime/libc_threads.c uses an ordinary constructor to set the fourth word
  to one before main. It stays nonzero across native thread joins, keeping musl
  internal locking active. It is a locking sentinel, NOT a real thread count.
  CMake includes it in all five Orbis executables and accepts only the audited
  libc.a SHA-256 dd3f25830490bc0aab6a87a1bce890a502e2ec874ac8c3169e37210c4e49aef7.
  A mismatched-archive control is rejected (build/allocator-sdk-control.log).
- First corrected run-mzmqig5m reported threads_minus_1=1 and passed the stress
  phase and TLS checks. Final probe also requires that live flag to be nonzero.
  Final repeated runs and hashes are in ports/orbis/verification.json.
- This addresses the reproduced allocator race. It does not implement musl
  thread creation, complete stdio locking, C++ TLS destruction or a full native
  threading ABI. Performance/fairness of SDK internal lock contention and
  physical PS4 behaviour remain unverified. No Roblox code has been executed.

## Guest errno and logarithm milestone

- Added runtime/errno.cpp: __errno has a stable, initially zero cell per thread,
  allocated via the existing once/key bridge and freed by its key destructor.
  Access preserves native errno. Allocation/key setup failure aborts rather than
  returning a shared cell or null pointer. Reclamation volume is not measured.
- libc_symbols() combines pthread adapters with __errno. log/logf wrappers call
  native math, preserve native errno, set Android EDOM=33 for negative input and
  ERANGE=34 for either zero, and leave guest errno unchanged on valid/NaN input.
  Floating exception flags/modes remain unverified; this is not a general errno
  conversion layer for unimplemented libc calls.
- Four concurrent NDK guest workers check distinct live cells, stable pointers,
  initial zero, per-thread sentinels, native errno preservation, domain/pole
  errors and successful/NaN/infinite input. Eight host tests pass in
  build/errno-host-test.log. Native-errno alias and omitted-log-errno controls
  fail with worker codes 10 and 13 (build/errno-native-alias.log,
  build/log-no-errno.log).
- Updated provider coverage: 49 matching client names, 527 missing of 576.
  No Roblox code has run. The existing synthetic probe still owns private
  callbacks; these are excluded from reusable provider tables.
- IMPORTANT: the broad emulator run run-pdlmrkjw passed VM/JNI/loader/new errno
  and pthread tests, but the unchanged TLS eboot crashed in allocator __bin_chunk.
  Guest 0x50a6e4 minus module base 0x400000 resolves to 0x10a6e4, an allocator
  integrity-check HLT; 0x50a82b is also __bin_chunk. The standalone retry
  run-e0zye5dd passed. This was unresolved at that milestone; the allocator
  locking investigation and correction above now reproduce and address it.
  SDK __lock checks __libc+0xc (threads_minus_1), while probes create threads
  directly via scePthreadCreate. INFERRED: native creation may bypass musl's
  locking enablement; verify live state and controlled allocation contention
  before changing private libc state (now measured and corrected above). Sources
  inspected locally under build/
  openorbis-libc.h and openorbis-pthread-create.c are upstream master snapshots,
  not proof of the exact installed SDK revision. The new gate pins the actual
  installed archive and its measured private layout.

## Shared provider and first libm milestone

- Runtime/providers.cpp now supplies reusable pthread and math symbol tables;
  the existing guest probe uses these instead of a separate binding list.
  The pthread table has 45 exports, 39 imported by this client. Its synthetic
  test dependency stays libcordial_mutex.so; the future client provider is libc.so.
  Probe-only clock/name callbacks are not included in the shared table.
- Added seven libm exports: ceilf, floorf, frexp, frexpf, modf, modff and round.
  The NDK guest now has a real libm.so DT_NEEDED, resolved only by our table.
  It tests both rounding directions, half ties, output-pointer canaries, signed
  zero, infinity and NaN. -fno-builtin prevents folding away imported calls;
  ELF imports were checked. powl remains unresolved deliberately.
- Android x86-64 long double has 113 mantissa bits, versus Orbis 64. The current
  client imports fmal and powl among 63 NDK libm symbols. Never directly forward
  these two functions. Broader libm needs errno and floating-environment work.
  Subnormal/rounding-mode/exception-flag behaviour is not verified by this test.
- provider-coverage.py queries the compiled host probe's --symbols output and
  compares it to preflight metadata without executing Roblox. Current report:
  build/roblox-input/provider-coverage.json (at that milestone: 46 matching names and 530 missing)
  out of 576. This is name coverage, not complete semantics or startup readiness.
- Eight host tests pass (build/providers-host-test.log). Wrong-floor negative
  control fails with FAIL math provider 1 (build/providers-wrong-floor.log).
  Empty, duplicate and malformed provider inventories are rejected. Current
  emulator evidence and artifact hashes are in ports/orbis/verification.json.

## Concurrent loader lifetime milestone

- The loader probe now performs 16 fresh-load rounds, four threads per round,
  two dlopen references per thread. It checks one constructor, continued calls
  after closing the first reference, no premature destructor, and exactly one
  destructor after the last close. Each round joins all workers.
- This exposed a real emulator-path failure: run-4vafiis4 produced eight
  constructors/eight destructors in its first round. Pinned shadPS4 fstat leaves
  regular-file device/inode IDs zero; Bionic therefore could not recognise the
  already loaded DSO. Patch 0005 adds an Orbis-only exact absolute-path fallback
  when identity is missing. Normal inode lookup stays first; force-load,
  caller-supplied descriptors and nonzero file offsets do not use the fallback.
  Symlink/hardlink aliases and filesystem replacement with missing IDs remain
  unverified. This is not evidence of a physical-console fstat defect.
- Host tests: all eight pass, build/lifecycle-host-test.log. An intentionally
  leaked second reference fails round zero with constructors=1/destructors=0,
  build/lifecycle-leaked-reference.log. The pre-fix emulator failure is the
  control for the actual loader fix. Final report paths/hashes are in
  ports/orbis/verification.json.
- Scheduling/signal inspection found native scheduler policy IDs 1/2/3 versus
  Android 1/0/2; pinned shadPS4 pthread_sigmask forwards `how` directly to the
  Linux host. These require deliberate ABI translation and separate runtime
  checks before adding providers. No new scheduling/signal support is claimed.

## Guest read/write lock and name milestone

- Added runtime/rwlock.cpp: native-object registry for 56-byte, 4-byte-aligned
  Bionic rwlocks. Supports private/default init/destroy, rdlock/wrlock and both
  trylocks. Pending operations/holders prevent destruction; unsupported
  shared/non-default attributes are refused. Fairness and timed locks are untested.
- NDK guest-created readers coexist with main's two read acquisitions. A writer
  then acquires exclusively; trylocks and destroy return busy while held. All
  workers are joined and the locks destroyed before guest unload.
- Added thread setname_np/getname_np, Android length/error checks, a private
  33-byte Orbis read buffer and refusal of native names longer than Android's
  limit. Both self and cross-thread renames are read back. The Orbis guest also
  checks a real 32-byte native name is refused without touching its 16-byte buffer.
- Fixture now targets Android API 26 with GNU declarations for getname_np.
- All eight host CTests pass in build/rwname-final-host-test.log. Final Orbis
  artifact passes in run-0l1jb369 and run-kxb6pmaa under build/orbis-loader/emulator-runs.
- Host controls deliberately use a read lock for writers or skip name changes.
  They fail rwlock case 8 and thread case 121 (logs build/rwlock-writer-is-reader.log
  and build/thread-name-noop.log). The fixture preserves the first worker failure
  so a later stack check cannot hide the actual cause.
- The synthetic provider registers 39 of the inspected client's 44 pthread import
  names, with partial semantics where explicitly documented. Roblox is not loaded.

## Earlier guest thread creation milestone

- runtime/thread.cpp adds joinable guest create/join/self/equal/exit and attribute
  init/destroy/stack getters/setter/getattr_np. Host attribute objects stay outside
  56-byte Bionic objects. error.h shares native-to-Android errno conversion.
- The guest itself creates four custom-stack workers and one default-stack worker,
  destroys creation attributes before release, reads back live stacks containing
  local addresses, verifies identity/canaries, joins results and counts five key
  destructors. One worker calls guest pthread_exit explicitly.
- All eight host CTests pass in build/thread-final-host-test.log. The final eboot
  passes twice: run-21ls42q1 and run-e7f3kz9l in build/orbis-loader/emulator-runs.
- Earlier run-zfj2ry4c failed code 112 because the test required an exact stack
  size. shadPS4 adds 128 KiB for HLE; later guest readback measures 131072 bytes
  above the first request. The adapter always returns the real native allocation.
- Negative host control build/thread-ignore-attributes.log deliberately creates
  threads without their supplied attributes and fails code 11. No control code
  is in the production adapter.
- Detached attribute state returns ENOTSUP rather than claiming lifetime support.
  The synthetic provider now registers 33 of the inspected client's 44 pthread
  import names; this is not full semantic coverage or client integration.

## Earlier guest once/key milestone

- Added pthread_once and key create/delete/get/set to the synthetic provider.
  Once uses Bionic's four-byte control and acquire/release publication. Keys get
  separate guest IDs; native key handles never become guest key integers.
- Four workers call once 100 times each, observe exactly one initialisation,
  verify published data and thread-isolated values. Guest destructors check that
  native exit clears the value, re-arm once and run eight times in total. Key
  deletion does not invoke a destructor; stale IDs are refused.
- Eight host CTests pass in build/keys-host-test.log. The final combined eboot
  passes in run-jo0mn269 and run-oz7eesr3 under build/orbis-loader/emulator-runs.
- A separate host build omitting the native destructor fails `FAIL key cleanup 1`
  in build/keys-no-destructor.log. Production source was not changed for control.
- Initialisers which throw/exit/cancel and unload of live guest keys are not
  supported. Workers are still host-created; guest pthread_create and thread
  attributes/lifecycle are the next required ABI boundary.

## Earlier guest condition milestone

- runtime/mutex.cpp now provides Bionic condition init/destroy/wait/timedwait,
  signal/broadcast and attribute init/destroy/setclock, sharing the actual host
  mutex objects already registered by the mutex adapter.
- The NDK guest verifies wait/signal/broadcast with four workers, mutex ownership
  after wake/timeout, busy destruction, 48-byte/4-byte-aligned condition storage,
  canaries and valid/invalid attributes. Timed waits cover both realtime and
  monotonic clocks, invalid nanoseconds and Android ETIMEDOUT=110.
- The kernel condition-attribute clock must map Android monotonic 1 to Orbis 4.
  Native absolute pthread_cond_timedwait returns raw Orbis errno, unlike sce*
  calls; these error paths are translated separately. A probe-only clock reader
  supplies test deadlines; no guest clock_gettime wrapper is claimed.
- All eight host tests pass in build/condition-host-test.log. Emulator runs
  run-v64tdc7j and run-31rwnzrk pass under build/orbis-loader/emulator-runs.
- Negative host control build/condition-wrong-clock.log changes only the host
  condition clock to realtime. It fails deadlines case 6 (early timeout), while
  the normal host and emulator fixtures pass. The control stays in build/.
- Thread cancellation and general DSO-unload cleanup remain unsupported. The
  adapter is registered only in the synthetic probe, not a Roblox runtime.

## Earlier guest mutex milestone

- `runtime/mutex.cpp` adapts Bionic normal/recursive/errorcheck mutexes and
  mutex attributes using a synchronised host-side table, never pointer storage
  inside the guest's only 4-byte-aligned object. Android type/error numbers are
  converted explicitly. Unsupported process-shared initialisers are refused.
- The Android NDK-compiled fixture checks busy trylock, recursive depth,
  EDEADLK/EPERM, wrong-owner unlock, explicit attributes, canaries and 4,000
  increments with four workers. A distinct static mutex is first used by those
  concurrent workers. All fixture mutexes are destroyed before guest unload.
- Eight host CTests pass in build/mutex-host-test.log. The mutex eboot passes
  in build/orbis-loader/emulator-runs/run-mjlli6y2/results.json; verification.json
  records the repeat run and artifact hashes as well.
- Android headers are a new configurable build dependency:
  CORDIAL_ANDROID_SYSROOT (default /opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot).
- Native host mutex tests, guest mutex tests and actual client runtime remain
  separate. No Roblox constructor or gameplay has been executed.

## Earlier TLS milestone

- All five host CTests pass: `build/tls-host-test.log`.
- All four OpenOrbis probes pass in shadPS4 in
  `build/orbis-loader/emulator-runs/run-jv4fa4z_/results.json`.
- Final TLS eboot passes again in `run-fxyp7fcz/results.json` in the same parent
  directory. This newer report hashes both staged guest libraries as well.
- Guest-written TLS results: native PT_TLS rejected, missing emutls dependency
  rejected, initial/zero values, 64-byte alignment, two successive worker threads
  isolated from main, unload/reload resets values. These are synthetic guests.
- LLVM compiler-rt llvmorg-17.0.6 emutls.c is vendored unmodified with its licence;
  a minimal local int_lib.h supplies only bool and compile-time assertions.
  The build renames the entry point to avoid host runtime interposition and the
  probe exports its address explicitly under the Android ABI symbol name.
- Emulated TLS is linked into the new standalone probe only. No Rust runtime or
  Roblox integration exists. C++ TLS destructors and memory reclamation are not
  measured, and native ELF TLS is unsupported.

## Latest verified continuation

- First port commit `eb586d1` pushed to private `NichlasEk/RobduxPs4`; origin is
  that repository and upstream is the original luohoa97/cordial repository.
- Seven host CTests pass: `build/final-host-test.log` (including malformed ELF,
  wrong architecture, page conflicts, native TLS and Android-packed fixtures).
- All four current eboots pass in `emulator-runs/run-yy3l8ztt/results.json` under
  build/orbis-loader. The same loader eboot passes with Android-packed relocations
  in `run-81lghp0x/results.json`. These reports record staged guest library hashes.
- Four workers concurrently initialise the emutls runtime/controls, retain
  distinct live addresses, run 1,000 updates each and perform concurrent dlsym.
  Their pending dlerror messages and main's message remain independent. Earlier
  runs of this version also pass in run-hxacz432 and run-eg90mlbr.
- The downloaded signed client is under ignored build/roblox-input. Its x86-64
  library passes the 16 KiB layout check and has no PT_TLS; it uses DT_ANDROID_RELA.
  No Roblox code, APK, assets or library is committed or staged. Only hashes and
  interface/layout findings are recorded in CLIENT-PREFLIGHT.md.
- pyelftools 0.33 supports the read-only inspector. Host CMake uses
  `-DPython3_EXECUTABLE=/usr/bin/python3` here because another installed Python
  lacks that module; without it CMake explicitly omits the optional preflight test.

## Changes

- Separate CMake/OpenOrbis build, without altering the Rust application or GTK.
- A 16 KiB VM API with range/overflow checks and explicit RX execution probe.
- Cordial's pinned libjnivm built with OpenOrbis; the host build needs an explicit
  `string` include with debug code generation off on GCC 16's standard library.
- Bionic loader compiled through Cordial's existing RELR patch overlay plus
  local, conditional Orbis patches. All submodule working trees remain clean.
- SDK/musl `sys/cdefs.h` bridge, page size, executable path, thread IDs and logging
  compatibility for Orbis. `MAP_NORESERVE` is only dropped as an unsupported hint.
- Loader-private file mapping copies into complete anonymous pages and preserves
  read errors. Direct short file maps previously faulted while zeroing their tail.
- `sceKernelFstat` results are converted from the actual 120-byte kernel layout;
  the installed SDK's 32-bit `mode_t` otherwise shifts `st_size` by eight bytes.
- Fragment mapping no longer adds its in-page offset twice on Orbis; this caused
  a valid section table at EOF to request bytes past EOF with the copy adapter.
- An Android DT_NEEDED/JUMP_SLOT fixture imports a real host callback; loading
  without its virtual dependency must fail before its constructor can run.
- Explicit recursive Orbis loader mutex with checked lock/unlock results. The
  upstream FreeBSD compatibility macro silently used a non-recursive initializer.
  A control run enabling error checks without the fix aborted (run-fdksu1_t);
  the fixed build passes (run-darqhn_y). Kernel mutex attributes use pointer-sized
  backing storage because the SDK typedef alone is undersized for that ABI.
- An isolated Xvfb/shadPS4 runner with fresh profiles and own empty user folders,
  avoiding the emulator's unconditional first-user save-migration dialogue.

Build and run commands: [ports/orbis/README.md](ports/orbis/README.md).
Design scope: [ports/orbis/DESIGN.md](ports/orbis/DESIGN.md).
Artifact/dependency hashes: [ports/orbis/verification.json](ports/orbis/verification.json).

## Next work

1. Audit and implement native DNS/network setup and gethostbyname. Keep nice,
   futex and unsupported locale conversions explicit. Guest detached
   threads now have NDK/native-state tests; arbitrary concurrent DSO unload
   and physical thread reclamation remain unverified.
2. Extend the shared pthread/libm tables into full libc/libm/Android providers.
   Next: broader errno and
   floating-environment semantics before more math/libc.
   The inspected client needs
   576 symbols and ten libraries; none of the synthetic virtual libraries is a
   substitute for these. Preserve unresolved-symbol errors rather than success stubs.
3. Extend TLS tests to memory reclamation/C++ destructors and loader tests to
   nested constructor-driven dlopen/dlclose. Concurrent open/close reference
   lifetime, dlsym and thread-local dlerror are verified in the probes; nested
   loads and C++ TLS destruction are not. Native PT_TLS stays refused.
4. Define the Rust/Orbis runtime boundary. The existing Rust runtime still depends
   on GTK, glibc, D-Bus and Linux primitives; those have not been ported.
5. Bring up Android activity/JNI classes, then graphics/WSI, input, audio and
   networking. Real-console executable-memory permissions and graphics capability
   remain untested. The synthetic loader fixture does not establish Roblox support.

The loader's mapping adapter is not a general-purpose Android mmap implementation.
Unaligned offsets and shared mappings are refused. A 4 KiB Android layout with
different permissions sharing one 16 KiB PS4 page still needs a deliberate policy.
The separate `vm.c` API is not wired in as the loader's full memory manager.

No test processes should remain running. No console deployment was made. Older failed probe runs are retained under `build/` as diagnostics.


## 2026-11-22: 0.67 image returned; session repair and disk-only cache candidate

User confirmed image returned with 0.67 RAM shader cache disabled, but login
was lost. Do not call cache root cause established: the preceding 0.66 run
had zero cache hits and about 11 MiB RAM retention. Current physical PID 137
was read-only fingerprint-verified against exact 0.67: RAM cache disabled,
0 bytes/hits/writes, 682 compiles, 45 links, 558 presentations. No live code
patch, token read, cache deletion or current-app replacement was performed.

Found a concrete native persistence gap: native saved identity.json but only
loaded identity-bootstrap, which was generated solely by the host Python
helper. Native now parses the bounded saved JSON directly. An empty/invalid
present JSON never falls back to stale bootstrap. Save validates all four
getters before writes and rejects null/empty or auth-dropping snapshots; explicit
logout still clears. Own synthetic tests cover reconstruction without bootstrap,
empty/null getters, missing auth, Unicode, malformed identity, and logout.
FTP LIST proves /data/cordial-session is a directory mode 0700 owner 1. FTP
cannot traverse it; SIZE 550 does NOT establish absent files. Corrected local
metadata report. No cookie or identity contents inspected via tools.

Disk-only shader cache can be enabled with client-disk-shader-cache or the
package helper --disk-shader-cache. New directory cordial-shader-cache-v4
preserves the old 1331-file cache. RAM retention is off for the candidate.
Existing disk format verifies compiler identity, source, stage, size, magic and
checksum; added RAM payload checksum and valid-SPIR-V admission. This is
isolation/hardening, NOT proof of the white-screen cause or a physical fix.
Seven targeted session/compiler/cache tests passed including a fresh-process
disk-only warm run and exact SPIR-V comparisons; cache fixture also passed
ASan+UBSan. Native client_probe built successfully. Candidate package work
and private evidence: build/cache-session-investigation and
build/disk-cache-session-client-v1; build helper in build/remote-control.
Current 0.67 must remain running until user state is known (async question
asks signed-out, menu, or active game). No permission re-ask needed for already
authorized installation, but do not disrupt an unknown active login/game.
Next: finish candidate verification/upload, then physical cold/warm comparison
and user-visible image check. Session fix needs a real login/restart test; it
does not recover a lost or revoked token. Do not claim menu-speed improvement.

0.68 candidate finished: `build/disk-cache-session-client-v1/Robdux-Disk-Cache-Session-0.68.pkg`,
524222464 bytes, SHA256 `ad1245463697781c07ba228e205c09ca45a7adfe264f9e98328a0364467b2b8b`.
Only eboot.bin, SFO and added client-disk-shader-cache differ from 0.67.
Full FTP upload/readback succeeded; prior installed 0.67 full hash confirmed.
Uploaded only, NOT installed or launched. 0.67 PID137 left running; current user
UI state unanswered. Preflight record: build/remote-control/replacement-preflight-disk-cache-session-client-v1.json.
Read-only 0.68 measurement helper prepared at build/disk-cache-068-physical/cache-state.py.
Identity JSON parser also passed 100000 synthetic mutations under ASan/UBSan.

Physical game-start stall in 0.67: user reached a real game selection and
reported shader compilation then suspected hang. Four read-only snapshots
over 96.609 seconds show presentations fixed at 1096, compiles 1364, links 87,
loading_done 0. RAM cache disabled, bytes/hits/writes 0. Two bounded debugger
samples (~1.2 s each) captured 46 threads and detached successfully. Shader
worker waits in compiler_thread in both. Main changed from SessionBoundary::save
to another wait, Worker A also changed: process not wholly frozen, but no
frame/compile progress. Worker B same engine PC both samples; no engine
disassembly or modification. Cause NOT established. App left running; 0.68
still uploaded only. Evidence build/cache-session-investigation/game-067-*.json.

User authorized installing 0.68 after the first physical game-start test and
reported a total crash when trying to close 0.67. All four ports 2121/744/12801/9090
on 192.168.32.229 now refuse connection. Do NOT reuse PID137, ShellCore PID41,
receiver PID101, RPC stub/scratch or old BGFT/launch tickets after this crash.
Rediscover all identities/mappings and allocate a fresh validated session once
GoldHEN is restored. Async user request sent to restore GoldHEN and open receiver.
0.68 local package size/hash reverified; earlier uploaded/readback verified but
no install submitted this turn. Shutdown-crash cause unknown, not claimed fixed
by 0.68. Evidence: build/cache-session-investigation/post-close-crash-install-preflight.json.

0.68 installation completed after user restored BinLoader. Verified debugger
payload loaded, fresh ShellCore PID41 / Receiver PID68 identities and code
fingerprints verified; fresh RPC session created. AppInstUtil was initially
unloaded: first replacement attempt stopped at module lookup BEFORE uninstall
or registration; preserved as replace-<068sha>-preflight-module-missing.json.
Loaded/fingerprinted module, then submitted replacement once: uninstall=0,
BGFT task1255, final bits403/error0/524222464 bytes. Full installed app.pkg
readback SHA256 ad1245463697781c07ba228e205c09ca45a7adfe264f9e98328a0364467b2b8b
matches exact 0.68. Receiver local task slot released after verification.
0.68 installed but not launched by assistant this turn; physical cache/session
behavior remains unverified, and previous closing crash is not claimed fixed.
Evidence build/remote-control/installed-disk-cache-068.json and
build/disk-cache-068-physical/. Preserved remaining prelaunch profiling logs.

0.68 physical menu measurement, PID71: user says session fix appears to work
and is in menu, but graphics extremely slow. Exact-ELF fingerprint verified.
Disk cache enabled, RAM cache disabled/0 bytes; 1508 then1516 writes, no write
errors, 8 hits, compiler compiles fixed682; links72 then76. Three bounded
debugger snapshots of 33 threads detached successfully. Shader worker waits;
main in poll_once. Worker A/B stacks change in closed engine (no disassembly).
Initial completed menu frames took54.65s and55.87s (exclude first718.68s startup
report containing loading progress). Timestamp-aligned render-thread futex
wait accounted54.78s across56.35s sample window for frame3; buffer map+unmap
0.107s, present0.007s. Frame4:29.71s with28.79s futex wait; frame5:34.62s
with34.18s wait. These locate long producer/synchronization delays before
rendering, not a proven worker cause or GPU percentage. Network continues;
no shader compilation during these waits. Later cadence improved:22 new
presentations over60.355s, no new input events; recent reports1-3frames over
1-2s with an11.4s gap. Do NOT quote early55s as steady-state or passive cadence
as active gameplay FPS. Async user request sent to move pointer/scroll20s;
no response yet. User has not been asked to close/restart; app remains running.
Raw timing evidence build/menu-profile-068-measure/, findings.json and
latest-window.json. Stack/counter evidence build/disk-cache-068-physical/menu-*.json.
Next discriminate worker work vs wake/scheduling delay with active input;
render wait dominance alone does not prove futex implementation defective.

User correction: severe graphics-loading pauses affect the signed-out menu
as well as signed-in. Do not restrict reproduction to authenticated content.
User said "kor pa" for wait-chain measurement. Implemented profile v2 event
chain + native TIDs, bounded 256-entry try-lock recorder with drop counters,
active-wait metadata, per-thread non-socket-read/socket times and 1-in-256
outer allocator lock wait/hold samples. No guest code changes/hooks. Existing
heap guards/quarantine/locks and disk/session behavior preserved.
Five targeted tests passed (profile, native guard with profiling enabled,
bionic mutex/futex, native session, host session); native client_probe built.
Initial semantic fixture could drop concurrent completion events by design;
serialized only fixture completion assertions, retaining explicit overflow test.
Sanitizer fixture passed; not evidence of physical performance improvement.
Building 0.69 measurement candidate, not yet installed. User is away from PS4
and prior close caused total crash; preserve current 0.68 rather than attempting
an unattended close. Upload and verify candidate; next physical install/run
requires user availability, not another permission question about scope.

0.69 exact PKG built and extracted: 629 files verified; SHA256
8328ef5d72c7adc10a23c0ae411391fd14ac1994b60cd4877458c2c036138f6f,
524222464 bytes. Only eboot/SFO differ from0.68; shader compiler fingerprint
identical, prior disk cache eligible. Full FTP staging/readback verified.
Six targeted tests passed plus ASan/UBSan profile fixture. Exact extracted PKG
Wayland emulator with isolated empty session and13GiB/swap0 cap reached first
presentation22.172s;308 additional presentations over45s; exitedcleanly.
195 wait events,0drops,40registeredthreads,3689allocator samples; renderTID8
post-start maxwait0.989s, maxsignal-to-return60us. This is inactive signed-out
control, not equivalently active gameplay or a physical fix. Evidence
build/wait-chain-069-emulator/. Other project's emulator left untouched.
User came to console and authorised swap.0.68 already absent at close preflight
(no foreground bigapp); no kill submitted. ReceiverPID68 resumed, health verified.
BGFT1257 installed0.69(bits403/error0/fullsize); full installed hash matches.
Receiverlocaltaskslotreleased. New processPID74 fingerprinted against0.69;
launch ticket1 result collected. Fresh MENUready then fallback command queued.
New profileversion2 and heapguard32MiB/4096 logs verified physically. Initial
startup watcher running at build/wait-chain-069-physical/watch.py; inspect
samples.jsonl/result.json before another watcher. No debugger attachment held.
User instructed to stay in menu for first measurement, not launchgame yet.

0.69 physical evidence now decisive on wait direction: renderTID101268
waited246.338s for Worker B TID101265, then returned20us after signal; next
waits65.481s/16us and18.904s/19us, same producer. Frames4/5/6 intervals
247.279s/66.818s/19.819s; draw times0.418s/0.605s/0.440s; presents19/13/23ms.
33inputevents recorded, no wait-chain drops. Thus late producer signal, not
slow post-signal resumption, dominates these gaps. Root work inside Worker B
not fully established: menu-stack1 caught B in crc32_z -> asset_open and A
in Guard::Guard android.cpp:21 atomic spinlock (addr2line verified). That
lock covers allocation/extraction/CRC. Later stacks2/3 showed B inside closed
engine, A timedfutex, renderfutex; do NOT claim CRC explains all246s. Earlier
startup stacks2/3 caught render inside nir_validate_shader/radv_optimize_nir
-> PSBC -> vkCreateGraphicsPipelines -> ps4glCreateProgramSPIRV, a distinct
GPU-code compilation stage outside SPIR-V disk-cache counters.
Cache:682initial hits/12compiles vs682cold, later752hits/129misses/132writes,
0writeerrors. User says cache probably accepted, some more graphics eventually
appear; no exhaustive visual validation, no cache purge or live patch.
User specifically wants waits BETWEEN drawing fixed, not a tangent on missing
graphics. Latest request asks whether measurements have produced a result:
answer with246s producer wait and20us resume, while keeping root-work uncertainty.
Live own-profile read helper build/wait-chain-069-physical/live/read.py uses
exact ELF/DWARF WaitSlot offsets and fingerprinted reads; no injection or
sensitive data. Latest capture path in latest-capture.txt; all sampler sessions
detached. User at console; appPID74 remains running. Overall instrumentation
overhead on PS4 has not been A/B quantified. Do not blame/prove it from sparse
thread samples. Next focus producer B and asset-open phase/lifetime/cache costs;
do not silently disable heapguard or CRC verification.


## 2026-11-22: CPU heap memory-type investigation, 0.70 candidate

0.69 physical evidence separates long producer waits from wake latency: render
waited 246.338 s for WorkerB and returned 20 us after its signal. Another sample
places WorkerB in crc32_z/asset_open and WorkerA spinning on our asset lock;
this does not establish that CRC accounts for the entire interval.

New asset profiling (MENU_PROFILE v3) records lock, lookup, allocation,
extraction, CRC and descriptor verification with anonymous resource keys,
repeat totals and active phases. Fixed queues/tables explicitly count drops.
Existing locking and full CRC/descriptor checks remain enabled. Five targeted
host tests passed; asset fixture also passes ASan/UBSan.

native_heap.c currently requests literal memory type 3, SDK WC_GARLIC.
Hypothesis: CPU reads from this backing explain severe console-only delays.
No heap type change made. New opt-in memory_read_probe.c compares 1 MiB of
synthetic identical data using the actual crc32 function, two timed reads each,
ABBA type order WB_ONION(0), WC_GARLIC(3), 3, 0. Checksums and allocation cleanup
must pass. Marker client-memory-read-probe runs it before launcher MENU ready;
read /data/cordial-memory-read.log before selecting fallback on hardware.

Candidate build/asset-profile-client-v1/Robdux-Asset-Profile-0.70.pkg:
524288000 bytes, SHA256 30d5812fed93d8c14b27f5df5e8967f52abf72aba6acf587cc90ca62b3894b02.
630 extracted files verified. Versus 0.69 only eboot, SFO and new probe marker
change; complete-spv-v3 compiler identity unchanged. Native build passed.
Isolated emulator probe passed: type0 2063/1940 us, type3 1961/1974 us;
these are NOT hardware timing evidence. First graphics present 21.413 s.
Physical installation/measurement pending at this checkpoint; inspect
build/asset-profile-070-emulator/result.json and remote-control journals.
Pre-close 0.69 logs preserved under build/asset-profile-070-physical/preclose-069.
Rollback exact 0.69 package remains untouched.

Physical 0.70 installed/readback verified, BGFT1259, launcher started; did not
select fallback. Console probe PASS: WB 4544/4533 us vs WC 50035/50089 us,
identical checksums, unmap/release all zero. About 11x CRC-read penalty confirmed.
Evidence build/asset-profile-070-physical/cordial-memory-read.log. This does not
prove total menu speedup. 0.71 candidate now changes only native_heap.c and
native_large_heap.c backing to ORBIS_KERNEL_WB_ONION; guest mapping.cpp and
GPU-specific allocators unchanged. Native build passed; package underway.

0.71 package built and 630-file extraction verified: 524288000 bytes,
SHA256 ffa4e3b2357ad89004a949312a5caad68d9bc2447d59e17bd506ac946cf88b86.
Isolated emulator passed, first present22.427s,601presentations at end,exit0;
asset records168resources/no drops. Five targeted host tests passed. Shader
compiler identity still matches0.70. Physical upload/fullreadback passed,
0.70 closed cleanly,0.71 BGFT1261 installation started. Check current status,
verify installed fullhash, release Receiver taskslot1261,launch and select
fallback only after fresh launcher ready. All helpers under remote-control
named cached-cpu-heap-071 or cached-cpu-heap-client-v1. Do not repeat mutation
without examining existing journal. Own counter observers adapted to exact
0.71ELF under build/cached-cpu-heap-071-physical. New summarize-assets.py
processes only our phase metadata; cumulative totals are thread-time, not wall.

0.71 installed fullhash verified, BGFT1261, physicalPID80. Synthetic ABBA probe
repeated the11x ratio (4540,49988,50355,4535us), all checks/cleanup passed. Client
started through fresh launcher; first FRAME_TIMING233.280s, then20.170s and29.347s.
User says menu is not appreciably faster; 0.71 is NOT accepted as symptom fix.
No debugger left attached. 132asset resources/0drops, aggregate CRC8.64s does
not explain the long gaps. Third active CPU allocation path discovered in
mapping.cpp (client-direct-memory marker confirmed enabled). 0.72 now changes
that CPU anonymous direct backing to WB_ONION too. Native build, shared file
mapping and direct ownership tests pass. User explicitly says "prova nästa";
prepare/install/run0.72 autonomously. GPU allocators unchanged. Candidate naming
cached-guest-heap-client-v1 / cached-guest-heap-072 under build; scripts prepared.
0.71 exactpackage is rollback, preserve all captured evidence. Do not claim
233vs321s provesheap-only speedup because shadercachewarmstate also differs.

0.72 package built, 630-file extraction verified, shader compiler identity
unchanged. SHA2568baf2ec39ccb94e350b728c22e7af47ef306e394da73323b5b7d1a3c6c01108b,
524288000bytes. Upload/fullreadback preflight completed; rollback0.71.
First emulator attempt exited1 in launcher paint/present before MENU ready and
before guest direct mapping activation; retained under cached-guest-heap-072-emulator.
Fresh isolated retry under cached-guest-heap-072-emulator-retry reached MENU ready,
probePASS, firstpresent21.645s; observation still underway at this checkpoint.
No native crash or OOM observed in the failed launcher attempt; root cause of
that intermittent launch failure not established. Do not claim repeated stability.
User reports0.71notfaster and explicitly authorized nextversioninstallation.

0.72 emulator retry completed:261presents,exit0; first attempt failure retained. Physical replacement started BGFT1263. Old0.71closed cleanly. Continue status/fullinstalledhash/release/launch/fallback using cached-guest-heap-072 helpers.


### 0.72 physical result / current running state

Installed package fullhash verified, BGFT1263completed/error0, Receiver slot
released after verification. ShellCore/Receiver remain sameboot current-session
files. Launched PID83; ELF fingerprints verified. Fresh launcher, then fallback
selected; all observers finished and debugger detached. Current running app0.72.
ABBA synthetic checksum/cleanup passed again; WB4533/4549us,WC49984/49901us.

Major observed improvement after changing guest anonymous CPU backing to
WB_ONION: first FRAME_TIMING interval27.459s versus233.280s on0.71; following
14images arrived over7.590s. At61presentations, post-first medianinterval1.001s,
max3.353s; subsequent owncounter73presents/input_events1 indicates idle menu.
Do not call idle1Hz an interactive FPS result. User confirmation of0.72navigation
still pending; they rejected0.71asnotnoticeablyfaster and authorized0.72.
No controlled cache-state-matched benchmark/repeated physical boots yet; do not
claim exact universal speedup or solved gameplay. Heap guards still enabled;
latest guard log captured separately; no diagnostic bypass.

Evidence build/cached-guest-heap-072-physical/menu-summary-1.json,
latest-capture.txt -> phase/wait/frame summaries, interval-summary.json;
result.json own counterobserver; privateclientlog contains only locally stored
runtime data. NativeCPU backing policy now WB_ONION in native_heap.c,
native_large_heap.c,mapping.cpp. Graphics memory allocations unchanged.
Exact tested0.72pkg sha8baf2ec39ccb94e350b728c22e7af47ef306e394da73323b5b7d1a3c6c01108b
must be preserved; do not silently replace it with a rebuiltartifact.
Next: user moves pointer/scrolls, capture ownframe/wait/assetlogs and correlate
actual input; the largest earlier inter-draw gaps no longer appear in this
initial0.72capture. Keep0.71exactrollback; no further deployment while gathering
this interactive result unless requested. No commits/push performed.

### Physical game reached, CPU policy pushed, texture bottleneck measured

User confirms0.72menu much faster and first entry into a real game. In-game
loading remains slow. User describes3Dgray/grid surfaces but colouredHUD.
CPU memory fix ONLY (native_heap,native_large_heap,mapping + CPU_MEMORY_POLICY.md)
committed/pushed d87c865cae106e7e638cdf950edf155d035f4841; origin/main verified.
Other existingdirty session/cache/profiling work remains local, not allcommitted.

PID83 fingerprintedstill0.72. Three game snapshots each detachedsuccessfully.
Game-framewindow79.513s/97images:draw55.591s includingtexture51.163s; presentation
1.132s,decode0.001s. Nestedtimers:do NOT sumdraw+uniform+texture. Cache64MiB,
197newbuilds,97budgetadmissionrejects (+1056999424bytes repeatedattempts),0slot
rejects,largest16MiB. Reuses+10641,cachehits+30051. Texturecacheactive, butworking
setpressurecausesrebuilds; notproofmissingtextures. Render sampledThin32packing
underuncachedsnapshot,thenmemcpytwice. Detailed findings TEXTURE_GAME_PROFILE.md.

User askeddebuggerscreenshots. Implemented privatecapture-display.py and
capture-display-paused.py underbuild/cached-guest-heap-072-physical; resolveDWARF
offsets/currentPID/maps/fingerprint before readingdisplay.swap->video_out.
GPUbufferlinear1280x720RGBA,readboundedchunks<=MAX_READ. Initialunpausedcaptures
metadatachanged; do notuseastear-freeproof. Consistentcapture:
build/cached-guest-heap-072-physical/display-1795380558871536913/frame-0.png
frame905,index0,metadataunchanged,paused0.917seconds,detachedtrue. Screenshotshows
colouredHUD/bluesky,palegridfloor/walls,whiteobjects. Thisalonecannotprovewrong
materials; ownunbound2Dfallbackissolidblack,notthegrid. Screenshotscontainplayer
names:keeplocalprivate,nevercommit. Capturepauseoutsideearlierperformancewindow.
Do notclose/reinstall:userrunningfirstgame. Nextcontrolledtexturecacheexperiment
and3Dcorrectnessinvestigationcanuseownadapterpaths;noenginepatching.
