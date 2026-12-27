# Orbis syscall compatibility experiment

## Purpose

This experiment evaluates whether a process-isolated Linux-to-Orbis ABI bridge
can coexist with the current Robdux architecture. It is a general compatibility
investigation for self-authored, explicitly opted-in programs.

## Motivation

Native Orbis and Linux use different syscall tables and error conventions even
though both execute x86-64 instructions. A raw Linux syscall instruction cannot
therefore be assumed to have Linux meaning on Orbis. The existing physical
diagnostic established that Linux-shaped syscall numbers collide with unrelated
Orbis operations and that Orbis reports errors using the carry flag and a
positive errno rather than Linux's negative `-errno` convention.

The compatibility experiment separates three questions:

1. Can a request be admitted for exactly one process and safely chained when it
   is unknown or belongs to another process?
2. Can a real raw syscall from a self-authored process later be intercepted and
   translated without corrupting the system or replacing another payload's
   handler?
3. What does an unmodified Linux-number syscall actually do on physical Orbis?

The first and third questions now have physical evidence. One-syscall
interception and rollback are physically verified; the complete resource
sequence is implemented in a new fixture candidate but is not yet physically
verified.

## Implemented components

- `ports/orbis/runtime/syscall_compat_policy.[ch]` implements the neutral policy
  core.
- `ports/orbis/runtime/syscall_compat_translate.[ch]` implements the
  host-tested Linux result convention and virtual descriptor lifecycle for
  `openat`, `read`, `fstatfs`, `lseek` and `close`. Resource access is supplied
  by callbacks; the core neither invents procfs data nor touches a kernel table.
- `ports/orbis/runtime/syscall_compat_resource.[ch]` exposes bytes owned by a
  real registered resource, performs process-aware copies, and reports its own
  `RBDX` filesystem type through the exact 120-byte Linux x86-64 `statfs`
  layout. It deliberately does not report Linux procfs magic.
- Activation requires an exact firmware value, expected dispatch owner,
  positive process id and non-zero per-process token.
- Requests from any other process or token bypass the compatibility handler.
- Unknown requests chain to the previous owner exactly once.
- Missing safe chaining fails closed with `ENOSYS`.
- No title id, game name, syscall number or filesystem path is embedded in the
  policy.
- `ports/orbis/runtime/syscall_compat_fixture.c` is a standalone synthetic
  fixture and is never linked into the client.
- `ports/orbis/package-syscall-compat-fixture.py` gives the fixture its own title
  id, `RBDX00901`, and stages no APK, engine library, client settings or session
  data.

## Verification

Host tests passed the policy, translator, real-resource and standalone-fixture
tests. The same
policy and fixture cross-compiled successfully with the installed OpenOrbis
toolchain.

The translator test passes the complete open/stat/read/seek/close lifecycle,
negative Linux `-errno` results, descriptor retirement and policy composition.
Its foreign-process control chains to the previous owner without calling the
translator. The translator and policy also cross-compile into the OpenOrbis
fixture target.

Physical candidate 0.01 was rejected as corrupt because its package omitted
the standard OpenOrbis files `sce_sys/about/right.sprx`,
`sce_module/libc.prx` and `sce_module/libSceFios2.prx`. The packaging script now
requires those files explicitly so the incomplete layout cannot recur.

Candidate 0.02 installed and ran on a physical PS4. The complete log is stored
at `build/syscall-compat-fixture-003/physical-cordial-syscall-compat-fixture.log`
with SHA-256
`2fd8fd3fa2b57a6d5c29eed043735fa67db7327c9318a7fa522bdff133651e0c`.
It recorded:

```text
FIRMWARE rc=0x0 version=0x09600011 text= 9.600.011
BEGIN pid=177 token_nonzero=1 owner_nonzero=1
OWN handled=1 next=0 value=42
UNKNOWN handled=2 next=1 value=1431194446
FOREIGN handled=2 next=2
PASS synthetic process isolation and owner chaining
```

This physically verifies firmware discovery, own-process admission, declined
request chaining and foreign-process isolation. The shell displayed a crash
afterwards because the minimal program returned from `main` after writing
`PASS`. The source now requests the established system-service exit instead;
that cosmetic correction has not been repackaged or physically tested because
it does not change the completed policy result.

Physical Robdux measurement candidate `1.08` executed Linux-shaped syscall 257
before loading `libroblox.so`. Its log reached the `RAW_SYSCALL begin` marker
but never recorded a return value. A fingerprinted debugger snapshot found its
only thread stopped at the instruction immediately after that syscall, inside
`raw_syscall_probe.cpp`, with the call originating from `main`. The live console
had ps4debug-NG 1.3.2 loaded; that payload owns custom syscall slots 257 through
262. Therefore this run proves that the Linux-shaped call collided with the
live dispatch owner and blocked rather than returning a Linux-compatible result.
It does not establish the behaviour of the original Orbis `lio_listio` entry.
The normal system-service close call then timed out and the process remained
present. Evidence is under `build/raw-syscall-108-physical/`. Do not launch
`1.08` again.

## What this does not prove

- The original policy fixture sends synthetic C structures. The separate kernel
  fixture does execute and intercept one real CPU `syscall` instruction, but
  only for its deterministic self-authored request.
- Physical run 003 verifies ps4debug-NG coexistence and bounded rollback for the
  one-syscall fixture adapter. V4 reached `openat` and `fstatfs` on hardware but
  disproved the slot-0 read design.
- The v4 resource bytes belong to the registered fixture process; no mapping or
  filesystem state is invented.
- No Linux filesystem has been emulated. Translating syscall numbers does not
  make Linux `procfs` exist on Orbis.
- This result does not demonstrate a change to Roblox behaviour or resolve the
  approximately 60-second `reason=304` disconnect.

## Prepared next experiment

The self-authored `RBDX00902` fixture opts in with a fresh token and executes
one benign raw syscall instruction. The pinned ps4debug-NG 1.3.2 patch captures
and chains its existing slot-257 owner, refuses to occupy slot 263 unless its
complete firmware-9.60 shape matches, and exposes authenticated deactivate,
reactivate and restore operations. The
physical run 003 demonstrated:

1. exact firmware and current-owner validation;
2. interception for the opted-in fixture process;
3. deterministic handling of one fixture operation;
4. exact single chaining for unknown operations and all foreign processes;
5. removal and independent readback of the original dispatch state; and
6. repeated physical runs with a disabled control.

The routing and rollback gate passed on physical firmware 9.60. The
original-state snapshot is preserved under
`build/sysent-owner-readback/clean-title-verified-2026-11-24T103422Z/`; the
procedure and hashes are in `ports/orbis/abi-bridge/README.md`. After the test,
slot 257 contains the ps4debug owner and slot 263 contains the stock kernel
entry. Emulator or offline build success is not physical-console proof.

V4-r2 separately wraps slots `0`, `3`, `8`, `138`, and `257` only for the
registered process and chains every other call to the captured owner. The
fixture executes the complete raw Linux-number sequence against its own real
resource bytes, then restores all five data slots; slot 263 remains an external
compare-before-write restoration after the fixture exits. The clean Ubuntu
24.04/GCC 13.3 build is
`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v4-r2.bin`, SHA-256
`ba3f1f4ed78ec184a0707e0c0e895e40433723bcb6093a742211813351996bf3`.
Package 0.03 SHA-256 is
`346a347996179d54d1eb3433d3e71c4965a445d52db96a33cdc63b6a1f2b8fbf`;
its full FTP readback matched.

Physical run 004 reached successful `openat` and `fstatfs`, then the fixture
exited at Linux syscall 0 before recording its first `read`. Slot 0 on
FreeBSD/Orbis is a machine-dependent syscall multiplexer (`SYSMUX`), so
`read(fd=4242, ...)` selected syscall 4242 instead of consulting `sysent[0]`.
The fixture had not reached authenticated rollback. A compare-twice recovery
restored slots `0`, `3`, `8`, `138`, `257`, and `263`; all six 48-byte writes
passed exact readback and the debugger remained healthy.

V5-r2 uses that ABI rule: `openat` returns virtual descriptor 264, and Linux
syscall 0 naturally multiplexes to wrapper slot 264. The multiplexer consumes
the descriptor, so slot 264 advertises exactly the two remaining arguments,
buffer and length. The clean payload is
`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v5-r2.bin`, SHA-256
`f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84`.
Package 0.04 is under `build/kernel-bridge-fixture-005/`, SHA-256
`035e5f3638a097b22e28a0f5e844462d68377e123c7426d0fdc137d299032d08`;
its full FTP readback matched. V5-r2 is not yet physically executed.

## Boundary


Honest extensions remain in scope: generic ABI translation for self-authored
programs, dynamic translation, process isolation, safe owner chaining,
diagnostics, rollback and compatibility with real resources exposed by Orbis.
The bridge must translate operations to real Orbis resources and report their
real results; client binary patching and fabricated resource answers are not
part of this experiment.

## 2026-12-26 — Robdux PS4 graphics performance, runtime 1.11

Built locally from main at `29a10511` with the graphics changes in the working
tree. The older physical 0.94 capture under `build/physical-094-playing-*/`
motivated the tests. Its last 60 records span 902 presentations, with 18
fresh CPU vertex allocations and 18 invalidations per presentation and about
5.61 MB of logical cache hits per presentation. Input was uncontrolled.
The recent 1.10 logs lack that breakdown. No physical speedup is established.

### Changes and controls

- Buffer and texture name lookups remember one slot per bucket. The full name
  and deletion state are checked on every hit. A collision uses the existing
  search. A VAO switch skips the 4096-slot collection scan when no deleted
  buffer is waiting for its last reference. The hints cost 10 KiB per context.
- Packed vertex slot metadata is separate from the large attribute keys.
  Cached copies now skip untouched leading rows for per-vertex inputs under
  the existing skip-zero policy. Constants, instance divisors, full-prefix
  conversion and zero-fill controls retain full copies. Original indices,
  shader vertex IDs, upload sizes and GPU ownership stay unchanged.
- The normal GL bridge enables the previously tested 32-slot CPU pool using
  page capacity. Idle storage can live longer, but live and idle payloads
  together still fit the 64 MiB cache budget. GPU cache settings, texture
  budget and resolution are unchanged. Guarded dispatch skips evaluating
  trace arguments when tracing is closed and keeps pending-command guards.
- To disable CPU recycling and page pooling, create the empty file
  `/data/cordial-cpu-packed-recycle-disable` before launch. Remove it and
  relaunch to restore reuse. This isolates pooling only. The live developer
  profiler retains its existing independent controls.
- For optional interval logging create `/data/cordial-runtime-timing` before
  launch or use `run-emulator.py --client-runtime-timing` with client Activity.
  Read `/data/cordial-runtime-timing.log` while the scene is active. The log
  restarts on GL startup, flushes every 30 presentations and stops after 4096
  records. It avoids per-call clocks, upload hashing and live policy polling.
  Remove the marker and relaunch for normal operation. Existing full and menu
  profiling take precedence.

### Local evidence

The Orbis probe has no Cordial MCP endpoint. Use the existing isolated display
runner and private client input channel. Host tests exercise GL operations and
cache bytes that are invisible to the desktop control interface.

Four runs per build on one Xeon E5-2697 v3 logical CPU, Clang -O2, in
A/B/B/A/B/A/A/B order. A is the graphics code from `29a10511`. B includes
the changes above. Medians measure isolated operations on Linux.

| Operation | A | B |
| --- | ---: | ---: |
| Bind buffer and set attribute pointer, 128 objects | 96.98 ns | 12.75 ns |
| Bind texture and resolve current unit, 128 objects | 100.18 ns | 10.88 ns |
| Alternate two VAOs, no pending deletion, 128 objects | 12.19 µs | 0.049 µs |
| Dense synthetic vertex batch | 3.00 ms | 1.09 ms |
| High-index synthetic batch, last 512 rows referenced | 1.89 ms | 0.046 ms |

Run `object_lookup_test --bench` in an optimized host build for the first
three operations. Each run uses 200000 buffer pairs, 200000 texture pairs
and 20000 VAO switches per table size. The separate local packing harness
uses five warm-up batches and 200 measured batches. Each updates one buffer
and packs 18 lengths near 16384 float4 rows twice each. Across those 200
batches per case the 3600 allocations became 3600 reuses with 3600 hits on
both sides. These synthetic sizes favour page reuse. Host mappings differ
from Orbis direct memory. Do not convert these savings into gameplay FPS.
Harnesses, control sources and raw results are under `build/perf111/`
(`bench.sh`, `bench.log`, `build-all.sh`, `pack-bench.c`).

- 123/123 host tests passed, including ELF preflight. ASan/UBSan with leak
  detection passed object lookup, CPU packed reuse and native vertex tests.
  Both OpenOrbis targets built. The standalone graphics fixture supplies its
  own no-op client-only hooks for linking. The runtime keeps its real hooks.
- The integer vertex fixture passed on GPU-backed shadPS4 with Vulkan
  validation, exit 0 and cleanup in `run-siuxzizc` (control), `run-d4unqi8q`
  and `run-9sjbwt1r` (final build). The new test poisons the unused prefix
  differently on a cache miss and hit and checks both the bytes and pixel.
  Validation reported a deprecated layer setting, no validation errors.
- Runtime-only `build/perf111/runtime-111/Robdux-PS4-Runtime-1.11.pkg`,
  RBDX00002, 46989312 bytes, SHA-256
  `45b35c499ee9957569d073f9cce95bed628594d0e6b23d8b62e0cac6f0850387`.
  All 35 payload files verified after extraction. Only eboot and SFO differ
  from local 1.10 r4. No client bundle or login is included. The extracted
  menu launched external client 2.749.0.1427 in a fresh shadPS4 profile.
  The signed-out screen was visually verified. The unbounded menu smoke
  test was stopped by the harness after capture. A second fresh launch with
  both timing and recycle-disable markers produced 22 complete timing rows,
  each confirming recycling and page pooling off and exact interval sums.
- Separate 45-second signed-out Activity tests used 250 acknowledged pointer
  moves over 25 seconds (10 Hz) with isolated profiles. Both 1.11
  (`run-3suwk_i4`) and 1.10 r4 (`run-nnf9kn0e`) finished observation and
  Activity teardown, then failed during the first guest finalizer with
  `mutex lock failed: Invalid argument` on RBX Worker A, exit -5. Cleanup
  completed. Cause unresolved. The 1.11 timing log contained 36 complete
  windows with interval sums matching elapsed microseconds. The signed-out
  screen did not exercise large vertex allocations.

Next physical test: compare the same world, camera, graphics quality and
movement route on the same console. Warm up before each window and maintain
active input throughout. Compare repeated runs with the pool on and off,
excluding startup, idle and partial windows. Record input cadence, draw count,
median and P95 intervals and fresh allocations alongside observed gameplay.
The 1.11 PKG passed full FTP readback on a physical PS4. The first launch
failed at `/app0/libroblox.so` because the external client was absent.
After provisioning, all 610 client files passed readback. The console log
confirmed a 1280×720 display, CPU page reuse enabled, and advancing
presentations and input events. No controlled physical FPS comparison was made.

## 2026-12-27 · PS4 controller and installation checks for 1.12

The local candidate is based on `0e30ad6c` with the changes in this tree.
The control was the extracted, published 1.11 package. The Linux MCP cannot
drive the Orbis pad, the launcher or its FTP installer. The emulator tests
used separate signed-out shadPS4 profiles on isolated GPU-backed Xwayland
displays. The test sent keys directly to the emulator window and used the
launcher's existing menu commands. No account was created or signed in.

### Input (#5 and #6)

The Android 2.749.0.1427 declarations include
`nativePassMouseWheel(FFF)V`, `gameActivity_onExperienceStart()V` and
`gameActivity_onExperienceStop(D)V`. The app shell also reports
`onGameLoaded`. The controller now follows the start and stop signals.
Pressing R3 at Home cannot preselect cursor mode for the next game.

- In shadPS4, 1.11 produced no wheel events for I/K and Q/U. Pressing M
  (R3) on the welcome page logged `cursor_mode=1 experience_started=0`.
  The two 1.12 trials delivered signed wheel steps without changing modes
  at the welcome page. The first held K for 850 ms and I for 650 ms,
  yielding six negative and five positive steps. Each shoulder tap sent one.
- On the signed-out date picker, with the pointer at (640,289), the right
  stick moved the day from 1 to 3 and back, then from 1 to 7 and back.
  R1 moved it from 1 to 2 and L1 returned it to 1. All three return captures
  matched the initial PNG byte for byte. Local evidence is under
  `build/input112/emu2/`. The date was never confirmed.
- At polling rates of 20, 30, 60, 120 and 240 Hz the host test counted the
  same 17 full-stick steps, seven light-stick steps and 12 shoulder steps
  over two seconds including the initial press. JNI fixtures covered the
  callbacks, exception handling and start, stop and rejoin transitions.

**INFERRED** — A stale cursor mode was an initial hypothesis for #6.
The report has no gameplay trace. The physical trials below reproduced
loss of movement even when the keyboard mapping was active.

### Installer and startup (#3)

An isolated standalone installer fetched the pinned 4,506-byte flag file
and matched the source copy. On loopback FTP, three installations of the
local 2.749.0.1427 APK matched all 610 files in an independently staged
client. The second repaired an empty flag file. The third repaired same-size
corruption in the APK, engine and CA file. Synthetic failures during readback
of each required component left the old selector and its files intact.
The later 1.14 checks cover the replacement rename with disposable files
on the console's FTP server.

In the extracted 1.12 package, a missing selector and an empty flag file
both showed the recovery screen. Circle returned to the launcher each time.
After installing a valid client in the same profile the launcher opened
the client. This covers the failure reported in #3. The cause of #2 is
unknown. On Linux Tk, all four installer actions now fit at the default
window size in Swedish and English. Missing APK input displayed an error
and re-enabled the actions. Windows has not been tested.

### Network report (#4)

In the last contiguous run of the attached network log all 16 recorded
`op=dns` results were `-2143223326` (`0x804101e2`, resolver timeout 226).
The trace caps this event at 16 per process. Earlier runs include successes.
The timeout identifies the failing operation, but the log does not establish
why the resolver timed out. Network behaviour is unchanged.

### Build and checks

- 125/125 host tests passed. Pad navigation, activity, bundle selection and
  installer tests passed five consecutive runs. ASan and UBSan passed for
  navigation and bundle selection. Nine installer tests passed under pytest.
- Cargo release build and formatting passed. Workspace tests reported
  2,166 passed and 60 ignored. A separate local issue form trial passed all
  188 issue bridge tests, form validation, lint and formatting. No issue
  replies or announcements were sent.
- OpenOrbis runtime-only `build/input112/runtime-112/Robdux-PS4-Runtime-1.12.pkg`
  is 47,251,456 bytes, title `RBDX00002`, SHA-256
  `7ab5cd6477855408fd61267411a5d31d1a4f9e667f179d1cae74e0962fc9668f`.
  Verification checked all 36 files including the original SFO application
  fields. PkgTool added the two publishing fields and a keystone. The final
  rebuilt eboot matched the tested copy. No APK, client or session was bundled.
- The physical PS4 received `/data/pkg/000Robdux-PS4-Runtime-1.12.pkg` over
  FTP. Full readback matched the local bytes before the rename and again
  after reconnecting. The 1.11 PKG remained available. The active client
  selector, required file sizes, flag file hash and content directory passed
  a read-only check. The following trial covers installation and gameplay.

## 2026-12-27 · PS4 movement on first spawn, runtime 1.13

### Physical comparison

The player confirmed that Home scrolling worked in 1.12. In Build a Bakery,
the camera and pointer worked but the avatar would not walk. A different
experience allowed walking in the same process. On the return to Build a
Bakery the failure recurred. The log shows all four movement keys going
down and up in the latter visit. The first movement followed the load by
34 heartbeat intervals. There was no pointer motion during that load.
The cursor toggle alone does not explain this case.

The runtime now offers the current pointer position with zero motion and
no clicks every 250 ms during a join and for eight seconds after loading.
An independent Options toggle selects the native PlayStation gamepad in
Roblox. See [the input notes](ports/orbis/runtime/GAMEPLAY_KEYS.md) for
the comparison switch and the older negative results in Zoo Tycoon.

On the physical console, the new client run reported the registered ABI
bridge and all six controller callbacks available. It sent no startup
hovers on Home. The first game received 42 hovers before the load callback
and 33 afterwards. The player could walk in Build a Bakery straight away
in the default mode. No native gamepad connection occurred before the
successful walk. The trace also shows both cursor transitions and 21
paired movement presses and releases in the first 122 heartbeat intervals.

On rejoining the bakery in the same process, the keyboard mapping failed
again. The session had 31 startup hovers before the load and 33 after it.
Thirteen WASD presses and releases left the character stationary. The player
pressed Options without leaving, then confirmed walking, turning the camera
and jumping with Cross. The log shows a native connection, left and right
stick events on axes 0 and 11 and two press/release pairs for button 96.

On the successful first visit the presentation counter advanced within
two heartbeat intervals of the load notification. On the return visit
it stayed flat for about twelve, beyond the eight-second hover window.
**INFERRED** — Load timing may contribute to the difference. The comparison
within that second visit establishes a working alternative using the
controller callbacks. Startup hovers alone were insufficient.

### Build and checks

- 125/125 host tests passed. Pad navigation and the activity boundary
  passed five consecutive runs. The tests cover the six JNI callbacks,
  incomplete exports, exceptions, stick vectors, trigger values, button
  release on mode changes, disconnect, rejoin and startup timing. ASan
  and UBSan passed for pad navigation and bundle selection. Cargo release
  build and formatting passed. Workspace tests had 2,166 passes and 60 ignored.
- The standalone PS4 client has no Cordial MCP endpoint. Two isolated
  shadPS4 runs of the extracted package used the signed-out welcome screen.
  On both runs Options enabled the controller. Left stick up selected
  Create Account, down selected Sign In. D-pad up and down selected the
  same items with byte-identical captures across both runs. R3 and Options
  restored the pointer and wheel. Axis and shoulder events were balanced.
  Neither run signed in or attempted a game. Local evidence is under
  `build/input112/emu4` and `build/input112/emu5`.
- `build/input112/runtime-113/Robdux-PS4-Runtime-1.13.pkg` contains
  47,316,992 bytes, title `RBDX00002`, SHA-256
  `e2a8e0a591ad058ce670e11411d5450d720f78861d3763b50fe165612b0b4f0e`.
  Extraction checked 36 files. No APK, engine or session was bundled.
  The rebuilt eboot matched the packaged copy after adding JNI fixtures.
- FTP readback compared every byte while staged and again after reconnecting
  to `/data/pkg/000Robdux-PS4-Runtime-1.13.pkg`. Both 1.11 and 1.12 were
  retained. This is a local test build.

## 2026-12-27 · PS4 runtime 1.14, DualShock 4 by default

The client now selects the native PlayStation mapping on every experience
start when all six controller callbacks exist. Home keeps the pointer and
wheel. R3 temporarily restores the pointer in a game. Options switches
between controller and keyboard mappings. In keyboard mode the startup
hover period now covers the first presentation after the load callback
plus eight seconds, bounded at 30 seconds from that callback.

### Physical console

The player reported walking, camera control and Cross to jump in Build a
Bakery without pressing Options, including on returning to the game. The
captured 1.14 log covers one experience start and a round trip through
R3 cursor mode. It shows an automatic native connection, input on axes
0 and 11, controller release and reconnection, and a balanced Cross press
on button 96. There were no keyboard movement events or startup hovers
during that interval. A separate second join is not visible in this log.
The existing v6 bridge registered successfully. No ABI change was needed.

### Verification

- The OpenOrbis runtime-only package
  `build/input112/runtime-114/Robdux-PS4-Runtime-1.14.pkg` is 47,316,992
  bytes, title `RBDX00002`, SHA-256
  `1e1572a94514a692b434a9d129b705e72cfc4a3360c96937d0f832b58aec5d17`.
  All 36 files passed extraction checks. The runtime contains no APK,
  engine, account session or bridge payload. Both full FTP comparisons
  matched, before rename and after reconnecting to the final name.
- In isolated shadPS4 runs `emu6` and `emu7` the extracted package reached
  the signed-out welcome screen. The left stick and D-pad selected the
  same items as in the 1.13 trial. Both runs passed mode switching, axis
  release and wheel checks. In `emu7` a missing client and an empty flag
  file each showed the recovery screen. Circle returned to the launcher,
  then a valid bundle started normally in the same profile.
- All 125 host tests passed. Pad navigation, activity, bundle selection
  and installer checks passed five consecutive runs. The startup timing
  test includes the observed twelve-second presentation gap. ASan and
  UBSan passed for pad navigation and client selection. The Cargo release
  build and formatting check passed. Workspace tests reported 2,166
  passed, zero failed and 60 ignored.
- Nine installer tests passed. Three loopback FTP installations each matched
  all 610 expected files, including repair of same-size corruption. On
  physical FTP, replacing a disposable file by rename and reading it back
  succeeded. Both temporary files were removed. The active client selector
  was left alone. Windows installer behaviour remains untested.

## 2026-12-27 · PS4 runtime 1.15, release notification

The launcher checks the public GitHub release list on a worker and shows
a matching newer PS4 package in the menu and early loading screen. The
package supplies the printed address and QR code. There is no download or
installer in the launcher. [Build and cache details](ports/orbis/package/README.md#runtime-release-notices).

### Package and local checks

- The runtime-only package
  `build/input112/runtime-115/Robdux-PS4-Runtime-1.15.pkg` is 47,579,136
  bytes, title `RBDX00002`, SHA-256
  `fa18cc20f8fed406c2bb49697c1fabb630a181b686501df4f0b9c0e15871e4a2`.
  Extraction checked 38 files. There is no APK, engine, user session or
  bridge payload. The ABI bridge is unchanged.
- All 126 Orbis host tests passed. ASan and UBSan passed for the release
  reader, controller navigation and bundle selection. The release reader
  found 1.14 in the saved GitHub response. Cargo formatting and release
  build passed. Workspace tests reported 2,166 passed and 60 ignored.
  Release, session, cache, input and bundle tests also passed five consecutive
  runs. Building the banner without qrencode preserved the address and
  version glyphs.
- The native launcher runs before the engine and has no Cordial MCP
  endpoint. Isolated shadPS4 runs used the existing launcher commands and
  screen captures. The emulator's LibreSSL expects `etc/ssl/cert.pem`
  relative to its working directory. Test profiles used the host trust
  store there. The missing-store control failed certificate verification.
- Runs `notice115-emu09` and `10` used an emulator-only package labelled
  1.13 with the same eboot and banner as 1.15. Both found the published
  1.14 package and displayed it. Cross left the launcher while the request
  was pending in 09. The loading screen then showed the notice. In 10 a
  stale cached result was replaced. The notice survived R1 and a round trip
  through the missing-client screen. QR decoding on both the launcher
  and loading screen returned `https://github.com/NichlasEk/RobduxPs4/releases`.
- Runs 11–19 used the extracted 1.15 package. The live comparison and
  repeat from cache were silent. Cross again left the menu before the
  response in 13 and the signed-out client presented frames. A synthetic
  cached 1.16 showed the notice, while 1.15 and the opt-out file suppressed
  it. These cases sent zero requests. Offline and failed TLS checks left
  the menu usable and wrote no cache. A malformed cache triggered a fresh
  successful check. Local results are in `build/notice115/verification.json`.

### Physical console

FTP delivery of `/data/pkg/000Robdux-PS4-Runtime-1.15.pkg` matched every
byte before rename and after reconnecting. Packages 1.11–1.14 were retained.
The tester confirmed the installed launcher displayed 1.15. Its first
check returned `UPDATE source=github installed=1.15 latest=1.14 notice=0 elapsed_ms=376`.
This is one measurement of the console's GitHub request.

An additional GCC warning check flagged ambiguous indentation in two
lines moved from the session JSON reader. After adding braces the GCC
check and all 126 host tests passed. The two linked ELFs differed only
in `.debug_info` and `.debug_line`. The shipped and rebuilt eboots differ
by 32 bytes. The package checksum above identifies the tested copy.

## 2026-12-27 · Physical PS4 frame timing and selectable game modes, 1.16–1.17

### Measurement

The 1.15 process reached Home after a full restart with the timing marker
present, but the access check did not start a log. The 1.16 test build
opened the same path directly with `fopen`. Both the initial display and
the replacement created on join reported `RUNTIME_TIMING enabled=1`.
The measurement keeps the normal 128 MiB cache, sampler variants, CPU page
pool and 1280 × 720 output. Frame-owner clocks record fence waits, queue
operations and retirement. Per-call timing, upload sampling and the older
live policy controls stay off. The opt-in benchmark reads one separate
mode file after each block of 30 presentations.

The Orbis launcher has no Cordial MCP endpoint. A tester operated a physical
DualShock 4. We aligned axis transitions in the client log with the monotonic
end times of the graphics blocks on the same console. The unmodified 1.15
heartbeat and the 1 FPS idle Home view are unsuitable gameplay controls.
Local captures live under `build/fps116/`. Raw logs, game content and
screenshots stay local.

### Build a Bakery on the physical PS4

In one loaded game, the pointer and pad event count stayed constant through
three Standard / Fast comparisons. The analysis starts 15 seconds after the
last stick release, skips the first report after each switch and ends before
the next movement. Each result divides presentations by their total elapsed
time. These are stationary controls. Timing and other players can still vary.

| Pair | Standard frames | Standard FPS | Fast frames | Fast FPS |
| --- | ---: | ---: | ---: | ---: |
| 1 | 180 | 16.03 | 510 | 22.06 |
| 2 | 420 | 19.56 | 450 | 26.34 |
| 3 | 330 | 18.56 | 540 | 28.39 |
| Combined | 930 | 18.42 | 1,500 | 25.33 |

Draws per frame averaged 212.7 and 211.4. QueuePresent took 9.93 and
0.083 ms per frame respectively. Fast allows the CPU to start the next
frame while VideoOut completes the last accepted flip. The driver still
checks completion and image ownership. The 95th percentile improved from
83.31 to 56.08 ms. Fast still had an isolated 362 ms interval.

The tester then held the right stick continuously for 78.046 seconds.
The planned one-minute camera turn used Standard, Fast, Fast+ and Standard
in that order. Reproduce the sample with the following command at repo root.

```sh
python3 ports/orbis/remote/summarize-runtime-timing.py \
  build/fps116/spin-result3.timing build/fps116/spin-result3.events --seconds 60
```

| Mode | Frames | Seconds | FPS | Median ms | P95 ms | Draws/frame | QueuePresent ms/frame | Fence wait ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard, both windows | 360 | 20.887 | 17.24 | 50.11 | 83.44 | 256.6 | 9.928 | 3.061 |
| Fast | 300 | 13.428 | 22.34 | 41.80 | 66.89 | 249.3 | 0.083 | 3.081 |
| Fast+ | 420 | 17.145 | 24.50 | 37.72 | 57.86 | 245.8 | 0.079 | 0.003 |

All 1,080 included intervals belonged to complete blocks inside the hold.
The first two seconds, release margin, crossing blocks and mode transitions
are excluded. Standard averaged 16.45 before and 18.46 FPS after the faster
modes. The last 18 seconds beyond the planned minute had a lighter view.
Complete blocks there averaged 153.6 draws/frame and 26.04 FPS in Standard.
Using the entire hold instead gives Standard 21.02 FPS at 203.1 draws/frame.
Differences in draw counts, streaming and the single turn limit attribution.
A presentation is an accepted frame. These measurements do not directly
measure scanout, input latency or GPU execution time. Nested scopes overlap.

Fast+ also queues one frame, uses two recording owners and attaches real
submission serials to the guarded GL fences. The turn recorded one such fence
per frame and zero pending guards. A subsequent free-play sample included
a 542 ms hitch. The tester saw no clear improvement in feel. A disappearing
building was later observed to vary with player population. Its cause is
unconfirmed. No graphics failure was logged. Both temporary benchmark files
were removed and absence was verified. The older diagnostic files were
untouched.

### Test packages and verification

- 1.16 was the measurement build. Its 47,579,136-byte runtime package has
  SHA-256 `aa0a16fd65c85109644228dad44d97a90946cb01ae528d6db8854a1df40af154`.
- 1.17 adds a launcher choice with left/right on the D-pad. Standard remains
  the default at each launch. The two optional modes apply to games only.
  The evidence above comes from manual mode transitions in 1.16.
- `build/input112/runtime-117-test/Robdux-PS4-Runtime-1.17.pkg` has 48,627,712
  bytes and SHA-256 `6f8c0479647556bea8ee91af28bac238ed6d1ee3f223b49cadf8b227dadd2652`.
  All 42 files passed extraction checks. Both runtime-only packages passed
  full FTP readback before rename and after reconnect. No APK, session data
  or ABI bridge changes are included.
- Cargo formatting, release build and workspace tests passed with 2,166
  passed and 60 ignored. All 127 Orbis host tests passed, including frame
  scope isolation and the synthetic input/timing comparison.
- Isolated GPU-backed shadPS4 run `run-l49bjkj7` passed the Vulkan validation
  fixture, guest PASS and exit zero. The fixture checks queued pixels, ordered
  exit drain, reset, display recreation and fallback without guarded dispatch.
  Extracted 1.17 runs `fps117-fastplus` and `fps117-fastplay` reached the
  signed-out screen after launcher selection. The former verified unmodified
  timing on that screen with an empty marker. The latter ran without one.

### Launcher selection on the physical PS4

The 1.17 launcher reached the online client with both temporary measurement
files absent. Runtime timing was disabled. The original switches for the full
developer profiler remained on disk and had no effect on these runs.

- The first launch selected Fast with Cross. The replacement display logged
  `GAME_FRAMES mode=1 frame_pipeline=0 deferred_flip=1 async_sync=0`.
  Leaving the experience logged mode 0 with all three settings off. The
  presentation count advanced from 1,070 to 1,160 after returning to Home.
- A fresh launch started at Standard. The tester selected Fast+ and confirmed
  another visit to Build a Bakery. The game logged
  `GAME_FRAMES mode=2 frame_pipeline=1 deferred_flip=1 async_sync=1`.
  Returning to Home produced mode 0. Joining another experience recreated the
  display, restored mode 2 and continued to render with stick input.
- The tester thought Fast felt quicker. In the first three ten-heartbeat
  windows starting just before the first active stick event on each visit,
  Fast averaged 19.94, 18.64 and 11.69 presentations/s. Fast+ averaged
  10.02, 10.17 and 10.27, then 19.14 in the next window. These are separate
  launches with different trajectories and loading. They demonstrate the
  variability of ordinary play. They do not establish which setting wins a
  matched comparison. Input-to-display latency remains unmeasured.

### Additional CPU check

A local lookup-only prototype compared a texture candidate bitset against
the existing hint and scan on one Xeon E5-2697 v3 logical CPU. The synthetic
mix used 1,600 lookups with 587 intended misses, based on the older 0.94
capture. For distinct buckets the medians were 98.65 and 16.00 microseconds
per batch. With all names in the same bucket they were 149.23 and 137.94
microseconds. The timings omit maintenance under actual cache churn. The
prototype stays outside the package. Its host result does not predict
console FPS.

The tester identified the second Fast+ experience as a parkour game and
reported smooth play there. We kept the three launcher choices and ended
testing without a blind comparison. No further measurement files were
created on the console. Build a Bakery's temporary slowdown remains
unexplained.

### 1.17 release review

The 1.15 update parser selected 1.15 from the GitHub release list. We
prepended an offline entry for `ps4-v1.17.0` with the tested package name
and size. The parser selected 1.17 for an uploaded stable PKG and kept 1.15
for a draft, a prerelease and a zero-byte PKG. This checks discovery before
publication. The six-hour cache still applies on a console.

Fresh extraction matched all 42 files and the saved package digest matched
both FTP readbacks. Replaying the one-minute input trace reproduced the
three 1.16 results above. All 127 host tests and six installer tests passed.
The physical results for 1.17 cover launcher selection, play and switching
between games and Home. They do not measure a guaranteed FPS gain.
