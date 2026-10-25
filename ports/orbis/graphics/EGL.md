# Bounded native EGL bridge

The optional Orbis graphics build implements the 17 EGL names imported by the
inspected Android client. This is a bounded adapter to the existing native
PS4GL owner, not a conformant EGL/GLES implementation.

`eglInitialize`, or a platform request for its native window, creates the native
1280x720 display, command owner and compiler.
A single configuration describes RGBA8-sRGB FIFO images with D32/S8 depth and
stencil, window rendering and interval clamping to 1. It reports a non-conformant
config and no conformance bits. Config selection supports the represented
attributes and explicit config ID selection; unsupported attributes fail.
The default client version is ES1, which is refused; version 2 is accepted.

One context and one window surface may exist. The surface accepts the opaque,
reference-counted native window supplied by the platform owner. The subsequent
[JNI Surface bridge](../runtime/WINDOW.md) connects Android window references to
this object, retains it through deferred EGL deletion, and obtains query dimensions
from the actual backend geometry. This is not a complete Android BufferQueue or
activity integration. Pbuffer creation, shared contexts, additional simultaneous
contexts/windows and ES3 contexts are refused. Config selection does not claim
pbuffer support. The limited inherited shader/types/filter/depth capabilities
also remain constraints on real client rendering.

`eglMakeCurrent` binds/unbinds the real PS4GL context. Unbinding completes pending
commands. Destruction of a current context/surface is deferred until unbinding;
then native GL resources are destroyed and GL state is reset for the next
context. Handles are not reused. `eglTerminate` similarly defers destruction of
current resources. `eglSwapBuffers` reaches the native frame submit/present path.
The prototype fixes the owner thread at attachment: other threads receive
EGL_BAD_ACCESS, and each thread has an independent error/reset slot using native
pthread keys. Moving contexts between threads and concurrent GL calls remain
unsupported. The underlying PS4GL current pointer is process-global.

The adapter's rules were checked against Khronos reference pages for
[context deletion](https://registry.khronos.org/EGL/sdk/docs/man/html/eglDestroyContext.xhtml),
[termination](https://registry.khronos.org/EGL/sdk/docs/man/html/eglTerminate.xhtml)
and [configuration selection](https://registry.khronos.org/EGL/sdk/docs/man/html/eglChooseConfig.xhtml).
The small ABI header contains scalar/opaque types and numeric constants from the
local NDK's public EGL header; the guest compiles against the real NDK headers
and links its public EGL/GLES stubs. Those stubs are not staged on PS4.

## Verification

```sh
python3 ports/orbis/run-emulator.py --emulator /path/to/shadPS4 --probe egl_probe
```

The NDK guest selects a config, rejects pbuffer and invalid native windows,
creates/binds a context, resolves and calls a GL function through
`eglGetProcAddress`, and runs the existing shader/uniform/texture-FBO pixel test.
It then clears and presents the default window surface twice. Native frame
counters confirm two successful presentations; the default window pixels are
not read back. This is separate from the verified FBO pixels. The guest tests
deferred deletion, stale handle refusal, fresh context state and termination
while current. A native worker checks wrong-thread refusal and error isolation.
Two final runs pass. Omitting native presentation leaves the count at zero;
omitting context reset fails guest case 120. Both controls are rejected.
At that original EGL increment the ordinary GPU fixture and all 16 host CTests passed. Host tests do
not run this native EGL owner. Exact reports/hashes are in verification.json.

The real-client diagnostic registers EGL and GLES without eagerly creating a
display. With the native-window provider added it reaches **fprintf**, before
constructors. The standalone JNI/window probe runs two complete EGL/GPU cycles
through its real Surface peer, but client JNI bootstrap, activity/window delivery,
audio, Roblox rendering, login/gameplay and physical PS4 remain unverified. Initialisation
failure recovery and general EGL conformance have not been validated.
