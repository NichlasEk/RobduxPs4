# Updating Roblox and Cordial on PS4

Use the last hardware-tested package stage as the baseline. Preserve its package
and manifest for rollback. From the repository root, fetch upstream and review
the changes, then run the signed client preparation tool.

```sh
git fetch upstream main
git log --oneline HEAD..upstream/main
python3 ports/orbis/prepare-client-update.py --baseline build/texture-cache-073/stage
```

The tool prints a new private candidate directory. Its release.json records the
APK version, engine version, signing certificate, SHA-256 digests and import
delta. Its inputs directory contains the engine and assets from the same APK
and the baseline settings. Pass it as --inputs to package-client.py. Preserve
the baseline package options when comparing builds. Verify all extracted files
with verify-package.py and check the runtime log for the embedded engine version.

## 2026-11-22 integration

Merged upstream 521f3274 (Cordial 0.34.2) on integration/cordial-0342 and
fast-forwarded local main. Roblox 2.748.1527 has 18 new imports relative to
2.742.1059. Four are weak linker section boundaries. Leave those to the loader.
The Orbis runtime supplies its own Android, codec, descriptor and binary128
math providers. Build and exercise those adapters before deploying.

Package 0.75 uses Roblox Android 2.748.1527 (engine 2.748.0.1527).
The APK SHA-256 is 6674ca356ed366c3b30f03112c859422e22cb436c850a48a04b6598f35fad786.
The tested package was built from the local development tree, including
existing local runtime and profiling changes. Keep this exact PKG for comparison.

- Robdux-Client-Update-0.75.pkg SHA-256 is fd9120db3a4b2f428586c3e37f55ed28fde23d2547e341cc297c06d912ced6b2.
- Package extraction verified 640 files. shadPS4 showed its first frame after
  23.175 seconds and reached 493 presentations during the smoke test.
- FTP readback verified the package at /data/pkg/Robdux-Client-Update-0.75.pkg.
- Physical installation and game testing are pending. Revisit a game that
  previously showed gray characters followed by error 304 and record whether
  textures finish loading and the session stays connected.

### 0.80 CPU graphics memory comparison

Physical 0.79 trace from the repeated Build a Keyboard test is under
build/keyboard-textures-py7rnw9d. The final six frame reports cover 12
presentations in 8.409 s. Texture snapshot work occupied 1.679 s of these
intervals and the instrumented ETC2/S3TC decoders had zero calls in that
window. The exact moment an object gained color was not captured.
The physical memory probe read the same 1 MiB twice per trial. CRC took
4.519/4.573 ms on WB_ONION versus 50.147/50.255 ms on WC_GARLIC.

0.80 changes the direct backing used by ps4glBufferAlloc for CPU-side
texture mirrors, mip chains, packed buffers and records to WB_ONION.
Vulkan image allocation and the 128 MiB texture retention budget are
unchanged. Compare time from gray geometry to colored surfaces, frame
timings and disconnect outcome separately on the same game. Keep 0.79
for rollback. The 0.80 package digest is
bcce4f790640791e534ebb76a093b7ce706dec35b28e99e3281a36a1b7c47d3d.

Physical PS4 acceptance, 2026-11-23: the tester reported a clear performance
improvement in Build a Keyboard and requested keeping this build. Some surfaces
remained gray and the same 304 dialog appeared. A private copy of the tested
PKG with the digest above is in build/hardware-accepted/0.80/.

The captured APK asset-manager totals show 111 distinct failed resource keys,
105 also seen in the 0.79 capture. None matched the exact name of a resource
in the packaged APK. The separate open/read trace reached its 32768-event
limit. It cannot exclude a later miss. The last recorded graphics counters
show zero texture-cache budget or slot rejections. These measurements do
not identify the visible surfaces or establish the reason for disconnect.

## 2026-11-24: `1.04`–`1.07` storage/AppBridge/ELF RX/Android identity and `304` kernel boundary

### Summary of `1.04`–`1.07` physical PS4 results (`2.748.0.1527`)

- **`1.04` (`Robdux-Storage-Policy-1.04.pkg`, `build/physical-104-304-capture`):**
  - `RbxStorage` SQLite initialized (`dbopencount=1`), `SharedPreferences` persisted cleanly, and `"WAITING FOR FIRST FRAME"` stalled for `78.49 s` (`60,336 ms + 18,150 ms`) due to `--save-cache` zero-filling + `fsync`ing `100 MiB` + `63.5 MiB` on encrypted `/savedata0`, plus `lstat` `EPERM` on `/savedata0`.
  - Disconnected with `reason=304` at `217,723 - 157,291 = 60,432 ms` (`60.43 s`).
- **`1.05` (`Robdux-Surface-Bridge-1.05.pkg`, SHA-256 `5a74338127202c715216703b5ebdeadfff8fdef969c1f82e7e803c799aba4a7c`, `build/physical-105-304-capture`):**
  - Restored fast `/data` cache mode (`6.14 s + 3.31 s` allocation, `0` `STORAGE_IO_ERR`), added `/savedata0` to `cordial_loader_lstat` `EPERM -> stat` fallback, wired all 9 `JNIActivityLifecycleCallbacks`, and added `ActivityBoundary::update_surfaces` (`surfaces updated app=1 game=1`).
  - Disconnected with `reason=304` at `107,554 - 47,070 = 60,484 ms` (`60.48 s`), with `0` socket errors in `cordial-native-network.log`.
- **`1.06` (`Robdux-Boundary-Trace-1.06.pkg`, SHA-256 `6e8ef0ddeb8fdf9123888534d2a9c8b5c0806e3331f00220f88a54bd45fccd77`, `build/physical-106-304-capture`):**
  - Added deduplicated `BOUNDARY_TRACE` instrumentation across `open`, `fopen`, `stat`, `lstat`, `statvfs`, `access`, `readlink`, `opendir`, `syscall`, `prctl`, `sysinfo`, `ptrace`, and `waitpid`.
  - Recorded **zero** `libc` calls to `/proc`, `/sys`, `/dev`, `/etc`, or `syscall()` between `11.19 s` and disconnect (`110,247 - 49,688 = 60,559 ms`, `60.56 s`).
- **`1.07` (`Robdux-Android-Identity-1.07.pkg`, SHA-256 `1a551759f4a5166463e99481db184822f2d780eb48f6c0527a41f725fe96302c`, `build/physical-107-304-capture`):**
  - Enabled upstream `patches/0001-map-engine-text-read-only.patch` in `ports/orbis/linker/prepare.rs` and `W^X` anonymous `PROT_EXEC` support in `ports/orbis/linker/io.c` so `libroblox.so` `.text` maps `PROT_READ | PROT_EXEC` (`RX`, never `RWX`).
  - Aligned `CordialIdentityDiagnostic`, `InitParams`, `SessionBoundary::getPlatformName`, and `properties.cpp` (`ro.build.version.sdk=33`, `ro.build.version.release=13`, `ro.build.type=user`, `ro.build.tags=release-keys`, `ro.debuggable=0`, `ro.secure=1`) to a consistent `android-tablet` Cordial profile, plus `PROP_TRACE`.
  - `PROP_TRACE` recorded **zero** `__system_property_get` calls, `BOUNDARY_TRACE` recorded **zero** `libc` calls after `13.09 s`, `JNI_THROWABLE` = `0`, and `reason=304` still arrived at `101,094 - 40,576 = 60,518 ms` (`60.52 s`).

### `reason=304` root cause: raw Linux syscalls vs FreeBSD/Orbis kernel

- **Observed upstream (`docs/vr/dynarmic-design.md` §9.6):** Approximately 62–67 s after joining, an engine worker thread executes raw Linux syscalls directly (`openat("/proc/self/maps")` -> `fstatfs` -> `read` -> `lseek` -> `read` -> `close`) without calling `libc.so`. When `openat` or `fstatfs` fails (`ENOSYS`), the client does not crash and the server disconnects with `reason=304` at ~67 s; when answered by real Linux `procfs`, 6/6 300 s runs pass. Upstream's control also showed the check does not run in every session (1 stop in 2), explaining occasional longer runs (`0.94`, `0.96` fresh cache).
- **Linux vs Orbis OS:** Android uses the Linux kernel, Linux syscall numbers, and `procfs` (`/proc/self/maps`), so Linux hosts (including `shadPS4` on Linux) execute raw `x86_64` `syscall 257` (`openat`) and `138` (`fstatfs`) against a real `/proc/self/maps`. Native PS4 Orbis OS runs a FreeBSD 9-derived kernel where syscall `257` is `sys_aio_return` (`-EFAULT`) and Linux `procfs` does not exist.
- **`INFERRED` & project boundary:** It is **inferred** from the matching ~60.5 s `reason=304` deadline, zero post-startup `libc`/`__system_property_get` calls, and upstream §9.6 that `2.748.0.1527` (`x86_64`) fails the same inlined raw-syscall `/proc/self/maps` check on Orbis OS. Per `AGENTS.md` and `ADR-001`, `libroblox.so` is never patched/hooked and synthetic `/proc/self/maps` state is never fabricated; native Orbis OS therefore remains blocked on `reason=304` whenever the server schedules that check.
