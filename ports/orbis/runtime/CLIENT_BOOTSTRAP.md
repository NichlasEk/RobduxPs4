# Client load and JNI bring-up gates

All strong static imports are registered. The native probe now separates:

1. dlopen returns after relocation and constructors; JNI_OnLoad is located but
   not called. This is the default client_probe run.
2. Explicit --client-jni-onload creates a process-lifetime libjnivm VM and calls
   JNI_OnLoad. ReturnNull=true prevents invented missing-class objects. FindClass
   is logged before/after delegation. A strict bootstrap subset of the Android
   framework is registered (ClassLoader and NativeGL device data).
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

The real client now passes that class-loader assertion, then aborts in WebRTC
helpers_android.cc:75 because WebRtcAudioManager is absent. JNI_OnLoad still
has not returned successfully. native/audio_classes.cpp has a Linux implementation
of Manager/Record/Track with PipeWire capture/playback and RegisterNatives
callbacks. Port those as a coherent audio path; registering empty classes or
reporting successful init without usable buffers/devices is not a solution.
See the current verification ledger for exact failed/passing runs and limits.

The Orbis output foundation is now `audio_output.h`: 48-kHz S16 mono/stereo,
480-frame writes repacked to 256 frames, explicit zero-padded drain, synchronous
native output wait, error propagation and close/reopen. It is not yet connected
to JNI. `audio_output_probe` tests sample order/ownership/error paths through an
injected sink, then native silence through sceAudioOut in shadPS4. It does not
verify audible playback. Next adapt Track callback and thread/buffer ownership
against this backend; capture remains unavailable and must not claim success.
