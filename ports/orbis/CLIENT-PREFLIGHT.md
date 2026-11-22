# Roblox 2.742.1059: read-only preflight

Measured 2026-10-25. Cordial's existing fetch_probe obtained Android build 3222
from APKPure and verified Roblox's pinned signing certificate:
`44932ea35a17a267372d71b54d1a0cb3da0dca5113e94406ae2fe18090ba1477`.
This is the mirror's offered build, not a claim about the newest Google Play build.

APK SHA-256: `86eb9e513c01b0d9f2b5658b390e53b9b9fb192aae307d91dd4792a57bc0e2f1`.
Extracted x86-64 library SHA-256:
`4892d8949918db453f72d3db64093bc985f3ed6dba870a6381d9f3be3b7a3338` (120,604,544 bytes).
Both files stay in ignored `build/roblox-input/`. No client code is committed.
The local full metadata report is `build/roblox-input/preflight.json`.

The three PT_LOAD segments have 16 KiB alignment, matching file/virtual offsets
at that granularity, and do not share host pages. No PT_TLS is present. Dynamic
tags include DT_ANDROID_RELA/DT_ANDROID_RELASZ; the packed table is 2,027,597 bytes.
The inspector does not decode this table. The own Android-packed fixture tests
that loader path separately; it does not validate this client's relocations.

There are 576 unique undefined dynamic symbols and ten dependencies:

- `libEGL.so`
- `libGLESv2.so`
- `libOpenMAXAL.so`
- `libOpenSLES.so`
- `libandroid.so`
- `libc.so`
- `libdl.so`
- `liblog.so`
- `libm.so`
- `libmediandk.so`

The four names absent from the upstream TSV are ceilf, floorf, hypot and system.
Absence from that TSV does not imply absence from the desktop resolver. None of
these names was implemented at the initial preflight. ceilf and floorf are now
in the shared Orbis math provider; hypot and system remain missing. No emutls or native TLS resolver
is imported; pthread key/once and many other pthread operations are imported.
The generic TLS probe therefore tests a platform capability, not a demonstrated
startup requirement for this exact client.

The next runtime boundary is Bionic-to-Orbis ABI conversion and Android APIs.
The existing Rust pthread bridge targets glibc; equal type sizes cannot establish
compatible initialisers or object layouts on Orbis. The loader's own host mutex
and LLVM emutls tests do not exercise guest Bionic pthread objects. A separate
NDK-compiled fixture now validates guest mutex/condition/rwlock/once/key, thread-name and joinable-thread adapters; the remaining
pthread operations and actual client integration are still missing. Graphics needs
an EGL/GLES implementation and a PS4 presentation path. JNI framework lifecycle,
audio, networking and authentication also remain unported.

At the earlier media milestone, the native-graphics Orbis diagnostic refused AMediaCodec_delete after
registering GLES, bounded EGL and the dependency-only OpenSLES library. Host still refuses libGLESv2.so; no client constructors, JNI_OnLoad or Roblox gameplay were executed. A successful
layout check is not a successful load or a promise of eventual compatibility.

The compiled-provider comparison now matches 61 import names: 39 pthread, __errno and
21 libm (ceilf, floorf, frexp, frexpf, modf, modff, round, log, logf, log2,
log2f, log10, log10f, asin, asinf, acos, acosf, fmod, fmodf, remainderf, remquof).
515 remain absent.
See build/roblox-input/provider-coverage.json and provider-coverage.py. Exported
names do not establish full semantics. At that milestone detached threads were
refused; they now have native-state and TLS destructor checks (runtime/DETACH.md). Of 63 imports exported by NDK libm, fmal and powl need a long-double ABI
bridge (Android binary128 versus Orbis extended80), not native forwarding.

The memory/fortify milestone reached 92 matches / 484 missing. The additional
31 names are 22 memory/string/search/sort operations and nine checked-buffer
operations. The earlier 61-name figure above records the preceding math stage.

The latest Android asset/configuration provider adds 15 matched names: now 107
matched / 469 missing. It is registered in the real-client diagnostic, which
still refuses a missing platform dependency before client constructors.

The log provider adds four client imports (five exports total): latest inventory
111 matched / 465 missing. Host and Orbis diagnostics now stop at libOpenMAXAL.so.

The existing Bionic libdl was missing from prior inventories. Its six client-used
entries now pass an NDK guest on host and Orbis, giving 117 matches / 459 absent.
This does not add a new library or advance the client's missing OpenMAXAL boundary.

An explicit resource audit now verifies all 596 APK assets, 87,090,374 bytes, via
an NDK guest and independent Python manifest on host and Orbis (run-ik4p0pqf).
This exercises assets only, without loading the Roblox engine. Physical PS4,
JNI lifecycle, rendering and gameplay remain unverified.

Latest: nine typed AMediaFormat operations are registered, while codec functions
remain unresolved. OpenMAXAL matches upstream's empty dependency policy with
xaCreateEngine explicitly unavailable. The client now stops at libGLESv2.so
(run-gb3amld5). Latest name inventory: 126 matched / 450 missing. No client
constructors have run; this does not prove graphics, codecs or gameplay.

With optional native graphics enabled, the current Orbis diagnostic initialises
PS4GL and registers the same 135-entry GLES table used by the NDK GPU fixture.
Two runs stop at libEGL.so, before client constructors. A registration-disabled
control again stops at libGLESv2.so. Host remains at libGLESv2.so. These are
library dependency results, not proof of resolving all client imports or of
running the engine. See native_gles_client_provider in verification.json.

The bounded EGL milestone now registers all 17 statically imported EGL names,
backed by the native display/context lifecycle tested in egl_probe. The current
Orbis dependency refusal is libOpenSLES.so. Android ANativeWindow/JNI integration
and remaining graphics semantics are still required; no client constructors ran.
See graphics/EGL.md and native_egl in verification.json.

Latest: the actual ELF has no static sl*/SL_IID_* imports. Registering an empty
OpenSLES dependency with explicitly unavailable slCreateEngine allows the native
diagnostic to complete the library walk and refuse the data symbol stderr during
relocation. The older upstream OpenSL comments describe another client build;
they do not establish this APK's import requirements. Audio remains unimplemented.

Latest: the client diagnostic additionally merges the 25-entry native stdio table
(24 names imported by this APK). After correcting standard-stream initialised data
and testing the opaque FILE boundary, relocation now stops at
AMEDIAFORMAT_KEY_I_FRAME_INTERVAL. Formatted/wide stdio and many other APIs remain
absent. See runtime/STDIO.md; this does not establish client startup.

Latest: all ten imported MediaFormat key data symbols pass NDK metadata tests.
The native client now stops at AMediaCodec_delete. All 14 imported codec functions
remain unimplemented. Base-provider name inventory (without stdio/native graphics)
is now 136 matched / 440 missing. No client constructors have run.

Current relocation checkpoint (2026-10-26): the native diagnostic refuses
ioctl after IPv4/IPv6 UDP socket addresses and integer socket options were added.
Actual Orbis nice changes, futex and locale conversion remain unsupported.
The client has not run constructors or JNI_OnLoad. See HANDOFF.md and
verification.json for the current test reports; numerical inventories above
record earlier milestones, not current coverage.

## Prepare a new Orbis client candidate

From the repository root, run the following with the stage of the hardware-tested
package as the baseline. Each invocation creates a private directory under
`build/client-updates/`. Supply `--apk PATH` to inspect a local signed APK.

```sh
git fetch upstream main
git log --oneline HEAD..upstream/main
python3 ports/orbis/prepare-client-update.py --baseline build/texture-cache-073/stage
```

Read `release.json` for the signed Android version, engine version, hashes and
new imports. The generated `inputs/` directory can be passed to
`package-client.py --inputs`. It retains the baseline client settings for the
comparison. The downloader uses Cordial's configured mirror and checks the
Roblox signing certificate. The preparation tool currently supports an APK
containing the x86-64 engine and packaged assets together.

Review new native imports against the Orbis providers. Upstream Android shims
in the Rust desktop runtime may require separate implementations for OpenOrbis.
Test a candidate package in the emulator, then compare menu, join and in-game
loading on PS4 with the exact previous package available for rollback.

The 2026-11-22 mirror check returned Android 2.748.1527 (22294), engine
2.748.0.1527, signed with the pinned Roblox certificate. The x86-64 image
passed the 16 KiB layout check and introduced 18 dynamic imports relative to
2.742.1059. Its runtime compatibility is pending. The 0.73 package contained
engine 2.742.0.1059 and supplied 2.742.0.1859 in the identity marker. The 0.74
comparison package corrects that marker using the same APK and executable.
