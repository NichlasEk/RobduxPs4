# Client load and JNI bring-up gates

All strong static imports are registered. The native probe now separates:

1. dlopen returns after relocation and constructors; JNI_OnLoad is located but
   not called. This is the default client_probe run.
2. Explicit --client-jni-onload creates a process-lifetime libjnivm VM and calls
   JNI_OnLoad. ReturnNull=true prevents invented missing-class objects. FindClass
   is logged before/after delegation. The Android framework is not registered.
3. Framework registration, Activity/surface creation, login/network, actual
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

The owner-preserving run advances into real FindClass requests. NativeGLJavaInterface,
NativeLocaleJavaInterface, NativeUserJavaInterface, LoggingProtocol, ClassLoader,
SessionReporterJavaInterface, AudioDevice and other Android classes are absent.
The client reports a HardAssert because NativeGLJavaInterface cannot supply a
class loader. JNI_OnLoad has been entered but has not returned successfully.
Do not add empty class objects merely to move this assertion: port the actual
upstream class-loader/framework implementations and their dependencies next.
