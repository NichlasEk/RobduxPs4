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
3. Remaining framework registration, Activity/surface creation, login/network, actual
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

The real client now reaches AGDK method registration but stops at missing
`setImeEditorInfoFields(III)V`. No Activity handle or real Surface delivery has
been verified. Earlier misses for finish and setWindowFlags were addressed with
observable cancellation and a bounded window policy. A real GetMethodID trace
establishes getWindowInsets returns androidx.core.graphics.Insets, not Object;
the exact descriptor and object identity are tested. Insets are zero because
this window has no Android chrome. Unsupported window policies throw.

Next port editor/input state, followed by the remaining AGDK lookup requirements
and launch flags/InitParams. The bootstrap callback currently explicitly fails;
it must not be replaced with an empty success handler. Configuration locales
are not implemented. The wrapper releases JNI refs, not a running native AGDK
instance; a production teardown protocol remains separate work. A Vulkan adapter
window or a successful lifecycle fixture is not a rendered Roblox frame.
