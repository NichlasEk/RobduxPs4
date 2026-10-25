# Cordial / RobduxPs4 — 2026-10-25

## Current state

Native Orbis port started in `ports/orbis/`. This is **not yet a Roblox client or
an installable game PKG**. The current milestone is four standalone PS4 probes,
including an Android ELF loaded by Cordial's real Bionic loader in shadPS4.

Checkout: `/run/media/nichlas/Kingston1TB/RobduxPs4/cordial`.
Upstream: `https://github.com/luohoa97/cordial.git`.
Base: `cf8aa92fe0055e652ff0aa8dc01d146979d20d6b`, version `0.34.0`.
The complete recursive clone is present. The port is published separately to
`NichlasEk/RobduxPs4`; upstream Cordial history and submodules are retained. The enclosing Kingston1TB Git repo is unrelated
(`EutherScryer`), so run Git in **this** checkout, not its parent.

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
compiler-rt. Native ELF TLS is rejected explicitly. No
Roblox APK or native library has been acquired, loaded or inspected in this work.
No physical PS4, login, game, graphics, network or audio result exists.

The emulator reports guest `exit(0)` through its fatal-error path and may keep a
dialogue open. The runner verifies PASS plus the explicit exit-zero record before
terminating its own process group. JSON records `observed_before_cleanup: true`
and `emulator_exit: -15`; that is supervised cleanup, not a clean emulator exit.
This emulator also calls unresolved `_fcntl` and `writev` stubs during the loader
probe. The observed ELF calculation passes, but descriptor flags and diagnostic
output through those functions have **not** been validated.

## TLS milestone (latest)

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

1. Extend TLS testing to concurrent first access, memory reclamation and C++
   thread-local destructors. The two workers currently run successively, with
   main retaining separate values. Native TLS relocations/registration are not
   implemented; the standalone build refuses PT_TLS before executable mapping.
2. Exercise concurrent loader calls and thread-local dlerror state. The current
   callback tests same-thread dlsym reentry during dlopen, not nested dlopen or
   cross-thread exclusion. Do not infer those features from the existing test.
3. Obtain a user-supplied official Android x86-64 Roblox build locally. Inspect
   PT_LOAD alignment/page sharing, imports, PT_TLS and relocations before running.
   Keep APKs and libraries ignored; do not commit or redistribute them.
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
