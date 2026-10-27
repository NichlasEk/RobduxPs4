# Real-client GLES 3 gate

The real Android client now reaches EGL context creation in shadPS4. In
`run-3inl7w3r` and `run-6gq3nz4l`, it chooses the FIFO config, creates a context
and a 1280x720 window surface, then reports:

> OpenGL ES 3.0 support or higher required on mobile hardware.

Its Vulkan attempt first reports that the Android version is too old. There
is no guest Vulkan provider registered. Changing the Android version would not
supply one. The GL failure is a real capability gate, not missing storage,
AppBridge initialization, or EGL thread ownership anymore.

The PS4GL provider deliberately reports `0.0 PS4GL experimental subset` and
`1.10 bounded translator`. Neither version string has been raised. A synthetic
GPU fixture or an EGL context is not a Roblox image. Real-client presentations
remain zero; there is no physical PS4 or gameplay result.

## Reproducible name inventory

```
python3 ports/orbis/graphics/audit-gles.py \
  /opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include/GLES3/gl3.h
```

`gles3-gap.json` records input hashes and complete lists: 246 GLES3 core entry
points, 186 matching exported names, 60 missing names. This is name coverage,
**not** 186 verified GLES3 implementations or a count of calls needed by Roblox.
The existing names also need semantic/format/limit checks.
Earlier prose counts overstated coverage by one; current counts are computed
directly from the checked-in inventory, and affected verification entries are corrected.

Integer attributes and instancing now have a bounded native implementation; see
`INTEGER_INSTANCING.md` for reuse and tests. A bounded GLSL ES 3.00 path now
connects shader-source compilation to integer attributes and instancing; see
`ES300_TRANSLATION.md`. This does not remove the real-client capability gate.

VAOs now retain vertex and element state with deferred buffer lifetimes; see
`VERTEX_ARRAYS.md` for GPU verification and limits.

Bounded std140 blocks and indexed uniform-buffer bindings are now connected to
native descriptors; see `UNIFORM_BLOCKS.md` for types, limits and readback tests.

Uniform/member reflection for the supported layout subset is implemented; see
`UNIFORM_REFLECTION.md` for public indices and test coverage.

Bounded immutable 2D byte storage and mip uploads are now supported; see
`TEXTURE_STORAGE.md` for formats, GPU evidence and remaining restrictions.

Float constant setters and ranged indexed triangles/strips are now connected;
see `VERTEX_RANGES.md` for GPU tests and bounded input/primitive support.

Bounded Finish and synchronous Flush now submit and wait through the frame owner;
see `COMMAND_COMPLETION.md`. Same-frame colour/depth/stencil continuation is now
verified in `FRAME_CONTINUATION.md`.

Remaining groups include:

- Remaining vertex queries and modern shader interfaces.
- Remaining block layouts, additional buffer targets and uniform value getters.
- Additional texture formats, immutable cube/3D/array storage and format queries.
- Multiple render targets, layered targets, multisample storage and blits.
- Asynchronous/shared-context synchronization, transform feedback and capability queries.
- Existing GLES2 gaps such as complete reflection, precision queries.

Before claiming GLES3, the renderer needs shader-language and pipeline support
as well as dispatch names. Extend real state, shader translation and native GPU
operations together, with independent readback tests. An alternative GLES layer
must be measured against the existing custom Vulkan driver's actual capabilities;
linking a library or advertising a version would not establish compatibility.

## Ownership

Activity construction needs a native window on the bootstrap thread. PS4GL
uses process-global compiler/context state. `cordial_egl_release_owner` explicitly
unbinds the bootstrap backend before EGL objects exist. The first eglGetDisplay
caller atomically acquires exclusive ownership. Other threads still receive
EGL_BAD_ACCESS. This is an initial handoff, not general concurrent EGL or context
migration. The native EGL fixture runs its existing GPU/readback lifecycle on
a different thread and verifies rejection of another contender.

Sampler objects now supply bounded 2D per-unit filtering and wrapping overrides.
See `SAMPLER_OBJECTS.md`; the ten new names do not imply full sampler semantics.

Default-block integer setters and ES300 type support are now present; see
`INTEGER_UNIFORMS.md`. The conditional-varying regression now passes with the verifier integer-abs
lowering patch; see `../emulator/INTEGER_ABS.md`. This does not resolve the GLES3 gate.

Bounded buffer copies and 64-bit size/usage queries now operate on the supported
CPU-backed stores; see `BUFFER_COPIES.md`. Mapping is now described in `BUFFER_MAPPING.md`; additional targets remain.

## Startup/teardown separation

The real-client startup probe now completes Activity teardown and guest exit(0)
after the clock-epoch correction in ../runtime/ACTIVITY_TEARDOWN.md. Its PASS
means the diagnostic lifecycle completed; graphics still rejects the subset
and presents zero frames. Version strings and the graphics inventory are unchanged.

Bounded synchronous fence objects now reuse actual GPU completion and support
waits, queries and deletion; see `SYNC_OBJECTS.md`. This is not asynchronous
execution or shared-context synchronization and does not resolve the capability gate.
