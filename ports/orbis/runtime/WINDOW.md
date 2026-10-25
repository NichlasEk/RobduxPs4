# Native window peer and JNI Surface

The Android provider exports ANativeWindow_fromSurface/acquire/release/getWidth/
getHeight. `window.cpp` owns opaque reference-counted window objects; a platform
owner supplies immutable dimensions and backend identity. `surface.cpp` registers
an actual libjnivm `android/view/Surface` class with release() and isValid(). A
Surface owns one native reference, fromSurface acquires another, and explicit
Surface.release or destruction drops the Java peer's reference. Release is
idempotent. Local/global JNI references are handled by the real VM, not by treating
jobject as an arbitrary native-window pointer.

fromSurface accepts a live Surface peer in the configured libjnivm environment.
Null objects, valid objects of another class, released Surfaces and pending Java
exceptions return null. The implementation does not clear a pending exception.
It does not support foreign JVM/ART environments or arbitrary invalid JNI pointer
values. create_surface is the platform's setup path, not an implementation of
all Android Surface constructors or SurfaceTexture. Class setup is performed on
the platform owner thread; peer acquisition/release is mutex-protected.

The object is a compatibility handle for this port's EGL provider, not a complete
Android native-window vtable/BufferQueue. CPU buffer locking, geometry changes,
SurfaceTexture, multiple displays/windows and application activity events are not
implemented. Successful handles are never advertised for those omitted APIs.

## EGL and graphics connection

The former private window token has been replaced by an owned window object.
The EGL platform bridge obtains its dimensions from the started native GL/display
backend via cordial_gl_geometry, instead of hardcoding eglQuerySurface dimensions.
The current display backend remains fixed at 1280x720. Window identity is tied to
the attached EGL owner; an unrelated pointer is rejected.

cordial_egl_native_window returns a borrowed platform reference and lazily starts
the backend. The platform must acquire a reference before handing it to another
owner. Creating an EGL window surface acquires a reference; deferred surface
destruction releases it only after the current binding is released. Android's
peer remains usable across EGL termination and reinitialization with unchanged
geometry. This describes the window handle and display configuration, not
persistent GL resources across eglTerminate.

Platform detach refuses outstanding Android/Surface references. After GL resources
are terminated, the final detach releases its own reference and destroys the
window object. Render-thread ownership remains enforced. New window dimensions
require an explicit future resize lifecycle; a restarted backend with different
geometry is rejected rather than silently changing a live peer.

## Evidence

`window_guest.cpp` is compiled against Android NDK native_window_jni.h and libc.
It calls a real JNIEnv table backed by libjnivm: GetObjectClass, GetMethodID,
CallBooleanMethod/CallVoidMethod, global/local references, IsSameObject and wrong-
class rejection. Two guest pthreads each perform 1000 acquire/query/release cycles.
The retained ANativeWindow remains usable after Java Surface.release.

On the host, the platform drops its own reference before running the NDK fixture.
Only the Surface and returned native references keep the object alive. After the
last release, geometry lookup fails. A second peer is kept alive by a global JNI
reference after its local reference is deleted; deleting the global reference
triggers the actual Surface destructor and final native release. A negative
control omits fromSurface's acquired reference and the fixture fails.

On Orbis, the same JNI/NDK path returns the window used by the existing NDK
EGL/GLES fixture. It performs two complete EGL initialization/render/termination
cycles, checks GPU results, presents four frames and retains consistent 1280x720
geometry. Detach is refused while the retained native reference or a global JNI
Surface reference exists. Deleting those references allows detach and final
window destruction. The runner uses GPU readbacks mode 2, requires the guest
PASS and explicit guest exit zero before process-group cleanup, and repeats the
same exact artifacts. This is shadPS4 evidence, not physical-PS4 verification.

The standalone fixture is needed because Cordial MCP cannot exercise this
pre-client Orbis/JNI/graphics boundary. Reports, artifact hashes, host controls
and Rust regression results are stored in ../verification.json under `window`.

## Client boundary

The official private client now reaches the missing `fprintf` import during
relocation. No client constructors, JNI_OnLoad, login or gameplay have run. The
real client diagnostic registers the providers but has not created its Surface.
Activity/GameActivity bootstrap still needs to create and hand this peer to the
client. The existing Android trace in docs/traces/render-bringup-sequence.log and
docs/analysis/render-gate.md should guide that integration; a synthetic test Surface
is not evidence of client rendering.
