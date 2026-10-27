# Client load and JNI bring-up gates

All strong static imports are registered. The native probe now separates:

1. dlopen returns after relocation and constructors; JNI_OnLoad is located but
   not called. This is the default client_probe run.
2. Explicit --client-jni-onload creates a process-lifetime libjnivm VM and calls
   JNI_OnLoad. ReturnNull=true prevents invented missing-class objects. FindClass
   is logged before/after delegation. A strict bootstrap subset of the Android
   framework is registered (ClassLoader, NativeGL device data and partial
   WebRTC audio). JNI_OnLoad now returns JNI 1.6 without a pending exception
   in shadPS4; this is not Activity startup.
3. Explicit --client-activity now returns a real Activity handle and delivers all
   six lifecycle/Surface callbacks when --client-settings supplies official settings.
   The five-second main-loop observation completes with zero EGL presentations.
4. Engine InitParams/AppBridge startup, remaining framework, login/network, actual
   rendering/audio/input and physical PS4 execution remain separate later gates.

The first all-imports run stayed inside dlopen and enumerated CPU frequency paths
past CPU 550000. A temporary diagnostic recorded Android sysconf selector 0x60
(_SC_NPROCESSORS_CONF), previously unsupported. Selectors 0x60/0x61 now map to
native _SC_NPROCESSORS_CONF/_SC_NPROCESSORS_ONLN instead of forwarding Android's
unrelated enumeration. Positive native values are returned; zero/failure maps to
an explicit Android error, preserving native/guest errno appropriately. NDK
fixtures check both actual native reports and controlled zero/ENOSYS/distinct
selector values. Page-size aliases and unknown-selector rejection remain tested.

In the current emulator/SDK, native sysconf reports 1/1. The emulator log also
shows its unimplemented cpuset_getaffinity entry returning zero. Treat these
counts as the SDK's conservative reported fallback, not measured physical CPU
availability or verified emulator topology. The adapter does not invent a CPU
count; cpuset emulation/topology still needs independent verification.

The initial direct JavaVM diagnostic reached JNI_OnLoad but failed on native
worker threads with "Failed to get reference to jnivm::VM". The next diagnostic
uses the same owner-preserving invocation boundary as native/jni_shim.cpp:
copy the real invocation table and delegate each callback with the owned VM,
since the observed guest calls cleared the public table reserved owner. A local
copy with cleared reserved0 is also checked before entry. The real owner
is checked before entry. This is normal JNI adaptation, not an engine hook or
in-process script facility. Exact results and outstanding blockers are in
verification.json and HANDOFF.md; do not infer successful JNI initialisation
from a successful dlopen.

MCP is still unavailable: the native port has no control socket/window or
framework startup. Explicit probes are therefore used at these boundaries.

The owner-preserving run initially failed because NativeGLJavaInterface could
not supply a class loader. The bootstrap framework now registers ClassLoader,
Class.getClassLoader and NativeGLJavaInterface.getDeviceStaticParams with the
same JNI descriptors as native/game_activity.cpp and native/android_classes.cpp.
Unlike the upstream loader, missing names never call ENV::GetClass (which would
implicitly declare an empty class). They produce ClassNotFoundException;
null names produce NullPointerException. The loader is owned separately per VM.
Registration must finish before client threads enter JNI and is not repeatable.

Native identity comes from the existing property provider. OS/app/SoC versions
are intentionally empty rather than advertising Android API 33 or a phone SoC.
Only getDeviceStaticParams is registered on NativeGLJavaInterface; other APIs
are still missing. Host and native fixtures exercise identity, missing names,
exception classes, all device fields, duplicate registration and VM isolation.
The host negative control that auto-creates absent classes fails.

Before the WebRTC increment, the client passed that class-loader assertion,
then aborted in helpers_android.cc:75 because WebRtcAudioManager was absent.
That run had not returned successfully from JNI_OnLoad. native/audio_classes.cpp has a Linux implementation
of Manager/Record/Track with PipeWire capture/playback and RegisterNatives
callbacks. Port those as a coherent audio path; registering empty classes or
reporting successful init without usable buffers/devices is not a solution.
See the current verification ledger for exact failed/passing runs and limits.

The Orbis output foundation is now `audio_output.h`: 48-kHz S16 mono/stereo,
480-frame writes repacked to 256 frames, explicit zero-padded drain, synchronous
native output wait, error propagation and close/reopen. It was initially tested separately from JNI. `audio_output_probe` tests sample order/ownership/error paths through an
injected sink, then native silence through sceAudioOut in shadPS4. It does not
verify audible playback. The Track callback/thread integration described below uses this backend;
capture remains unavailable and must not claim success.

The next increment connects Track JNI callbacks to that output foundation in
`webrtc_audio.cpp`. Callback signatures are checked against RegisterNatives,
PCM storage remains owned for the object's lifetime, and the worker attaches to
the VM and closes output on stop/failure. Stop joins before reuse; the VM must
outlive its audio objects. A stalled backend can still delay stop. 48-kHz
mono/stereo, factor 1 and same-buffer stop/start are supported; repeated init
is rejected to preserve the cached address. Unknown audio APIs remain absent.
Manager init returns false and Record init/start return -1/false because capture
is unavailable. No native capture callback or fake microphone data is provided.

The final real-client run now returns JNI 1.6 with no pending exception. This
passes the previous missing-manager assertion, not a voice session. The native
fixture separately proves callback-to-Orbis output with silence, alongside
injected-sink exact PCM and error tests. Full client startup still requires
GameActivity/InitParams, surface delivery and remaining framework support.

## Activity diagnostic gate

`--client-activity` explicitly advances past JNI_OnLoad, requires the private
APK, and uses a separate success marker. The installed asset manager, directory
paths, Configuration, Activity and Java Surface are owned by a process-lifetime
ActivityBoundary. It calls initializeNativeCode and only dispatches lifecycle
callbacks after a valid handle with no pending exception or finish request.
All six callbacks are preflighted for exact descriptors; partial transitions
cannot be replayed. The standalone fixture exercises the full sequence against
controlled native callbacks and the real Surface/native-window ownership layer.

The real client now returns from initializeNativeCode, attaches InputConnection,
accepts the explicitly supplied official settings JSON (native result 0), caches
139 traced flags and returns from all six callbacks. `run-cvn3wfhe` additionally
polls the prepared main ALooper for five seconds (23 polls). EGL counts remain
0 -> 0; no frame content or gameplay is verified. The runner waits for the final
observation marker and records lifecycle, observation and presentations separately.

Editor metadata and text state are observable; keyboard APIs record requests,
not a displayed keyboard. Locale, LocaleList, Resources and DisplayMetrics use
owned Configuration/Assets peers. Input events expose supplied data and reject
invalid pointer/history access. NativeHelper stores notifications; it does not
persist flags. The density is a diagnostic policy. Unknown Java APIs stay absent.

ClientBootstrap invokes nativeInitClientSettings and nativeInitializeNativeFlags,
validates results/exceptions, and serializes concurrent calls exactly once.
Failure is terminal; a worker attached here is detached here, while a caller's
existing VM attachment and exceptions are preserved. No-settings mode still
explicitly refuses bootstrap. The bootstrap module does not yet implement engine
InitParams or AppBridge startup. Follow upstream load.rs ordering and use an
actual extracted content directory for PlatformParams.assetFolderPath. Reuse the
real Surface for StartAppParams; do not use an empty placeholder.

73 host tests pass. Separate native Activity/bootstrap fixtures exercise callback
arguments, state, concurrency and failures. Negative controls that suppress editor
metadata or accept settings failure both fail. See verification.json for runs and
hashes. Lifecycle/fixture success is not client-rendering proof. AGDK shutdown is
still absent; the diagnostic keeps owned peers alive until process exit.

## Engine asset setup and filesystem staging

The real JNIAAssetManagerSetup.initNative now receives the static class and the
owned Activity AssetManager and returns without an exception (`run-ys8k6yv_`).
Calls are once-only, and exceptions make the Activity transition terminal.
The native fixture checks class/asset identity and refusal to replay a failure.

The runner stages all APK assets in a fresh /app0/assets directory and records
per-file size/SHA256 in a local manifest. The actual 596-file tree was read back
and verified. InitParams must receive /app0/assets/content; it is not yet wired.
Archive path/type/size rejection and cleanup are covered in apk_asset_staging.
74 host tests pass. Resource consumption by the engine, AppBridge startup and
rendering remain unverified; native asset setup returning does not establish them.

## InitParams and AppBridge wiring

The adapter now constructs typed InitParams/PlatformParams/DeviceParams and
StartAppParams with exact field/accessor descriptors. Startup receives the
extracted content directory and the original owned Surface. Unknown memory/OS/
physical-size data remains zero/empty; identity and dimensions describe the
Orbis diagnostic. Signed-out identity is explicit; no account is synthesized.

InitParams runs after asset setup and before lifecycle. AppBridge start is wired
after lifecycle. Duplicate calls and partial-failure retries are rejected. Host
and Orbis fixtures check real window-peer identity through the Surface accessor,
path/dimensions, order, and injected exceptions. All 74 host tests pass.

Final real run `run-bmzg4vl6` returns from InitParams, settings/flags and
lifecycle, and enters AppBridge. It faults on a null read at code address
0x202b4a2ea before returning. shadPS4 also rejects repeated 0x40010000-byte
mapping requests for lack of flexible memory; whether these cause the fault is
unestablished. An earlier run stalled during settings with the same refusals.
Both fail the bounded diagnostic and are cleaned up. The real AppBridge call
is reached, but successful app startup and rendering are not established.
Mapping source/reservation semantics and remaining upstream startup prerequisites
need investigation before choosing a fix.

## Bridge preparation order correction

Before StartApp, prepare_app now calls nativeAppBridgeV2InitWithParams,
nativeAppBridgeStartLuaAppDM and setTaskSchedulerBackgroundMode(false,
"ASMA.start"). MainGameActivity's setInitParams alone does not initialize this
bridge. Exports are preflighted, exceptions/finish stop later calls, and partial
preparation cannot be replayed. The fixture covers order, arguments and failures
at all three stages; the 74-test host suite passes.

Real runs run-301lv9fq and run-p5yqufjn enter bridge initialization but hit
RSL panic 7179168-Kernel,2090 before return. Lua/foreground/StartApp are not reached.
Optional large-mmap tracing establishes that 0x40010000-byte requests pass through
our guest adapter with protection 3 and flags 0x4022. Native anonymous mmap uses
the flexible pool and refuses them. No allocation behavior was changed; whether
these refusals cause the panic remains unresolved. The runner records each stage
separately and fails this incomplete startup.

## Direct-memory feasibility, before allocator integration

The native direct_memory_probe passes the same 0x40010000-byte size that guest
mmap requests. run-nmjq61jp verifies explicit full zero readback, per-page data,
protection calls, prefix/suffix trim, retained center data and exact physical
interval reallocation after release. A missing-page-marker negative control
fails. These are isolated shadPS4 results, not client or physical-console proof.

The guest mapper is unchanged. Integration requires paired physical/virtual
ownership, explicit zero-fill, split/release bookkeeping and tests for fixed
replacement, remap and error cleanup. In particular mremap's current discard
uses native munmap directly and would leak a direct physical allocation.
The RSL panic remains unresolved; this establishes a viable large backing pool,
not a demonstrated causal fix.

## Direct-backed guest mapper, opt-in

`--client-direct-memory` enables real direct backing for non-fixed anonymous
mappings >=256 MiB without execute permission. Anonymous zero-fill is explicit;
physical and virtual intervals are tracked through trims, fixed replacement,
and remap. Fatal physical release errors after virtual mutation abort rather
than claiming successful cleanup. Other mappings keep the previous path.

75 host tests and native direct_mapping_probe pass. The offset-corruption
negative control fails. Tests include mixed backing, full zero readback,
partial release, forced moving remap, preserved neighbour and zero-filled tail.

Real runs with 30- and 90-second deadlines now successfully map the 1GiB+64KiB
request. Neither logs flexible-memory refusal, RSL panic or null-read fault.
Both still wait inside V2InitWithParams until the deadline, so startup fails
its completion gate. This is a changed observed failure mode, not a completed
engine or a frame. Next locate that wait; attach was denied by host ptrace policy,
so launch the emulator under its debugger rather than changing host policy.
