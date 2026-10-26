# Shader compiler release hint

`glReleaseShaderCompiler` is registered in the ordinary GLES provider and proc
lookup. It is a resource hint: later compilation must still work. See
[Khronos ES specification, section 7.1](https://registry.khronos.org/OpenGL/specs/es/3.1/es_spec_3.1.pdf).

Compile/link already delete temporary glslang shader and program objects on
success and failure. The hint retains process-wide initialisation, whose lifetime
belongs to the context owner. It does not delete GL shaders, linked executables,
source strings or their logs. Without a configured compiler callback it reports
INVALID_OPERATION. There is no claim of additional memory being reclaimed.

The NDK GLES fixture exercises repeated releases before compilation, between
stages, after linking and between rendered frames. It verifies that pending GL
errors survive, new compilation/linking succeeds, and the existing executable
still produces the expected red and green triangles on a blue background.
A temporary control which finalised glslang on release fails compilation with
fixture result 1; that destructive code is not part of the implementation.
GL/EGL and actual-client reports/hashes are recorded in verification.json under
shader_compiler_release. These are host-emulated native PS4 binaries, not physical
PS4 results. The client refuses relocation at glCompressedTexSubImage2D before
constructors/JNI_OnLoad; no Roblox frame or gameplay is demonstrated.
