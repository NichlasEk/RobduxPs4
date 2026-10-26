# Renderbuffer integration candidate

The isolated renderbuffer_probe registers seven candidate GL entry points into
its own NDK guest table. They are deliberately absent from gl_exports.inc and
ps4glGetProcAddress: the production client still stops at glBindRenderbuffer.
The intended endpoint remains color, depth and stencil renderbuffer support,
followed by ordinary GLES exports and real client loading.

Implemented in this increment:

- Separate renderbuffer object namespace, lazy creation on bind, binding/size/
  format/component queries and bounded name allocation (32 records).
- RGBA4 and RGB5_A1 color formats backed by actual RGBA8 storage; component queries
  report eight bits. RGBA8 is also accepted by the candidate. RGB565, depth and
  stencil storage remain explicit errors, so this is not complete GLES2 support.
- CPU storage is allocated transactionally, within a separate 256 MiB budget and
  2048-pixel dimension limit. Vulkan render targets allocate on use through the
  existing managed color path; no successful empty rendering calls are added.
- Color attachments own object slots, not only numeric names. Deletion detaches
  from the currently bound framebuffer; other framebuffer references retain the
  old object across numeric-name reuse. Texture and renderbuffer namespaces do
  not alias. Replacing attachments and deleting framebuffers release old refs.
- Resizing ends the current render pass and replaces storage. Old GPU targets
  survive submitted references until the existing fence-based target collection.
  Collection now includes renderbuffer storage references. Context reset/teardown
  releases both CPU and GPU storage.

The NDK fixture verifies actual GPU clear colors and a shader-rendered triangle,
readback canaries, resize and invalid-size preservation, retained old attachments,
name reuse, texture namespace independence, replacement by a texture, zero-size
incompleteness and the record limit. The native harness also renders into an
allocated object, presents, resets the context and checks zero storage/target
accounting and no surviving object. Three final emulator runs pass, with existing
GL and EGL regressions also passing. Skipping exactly the second clear must fail
its blue-pixel assertion at renderbuffer_guest.c line 22. The first triangle
attempt exposed the backend's existing VBO-only vertex input requirement; the
final fixture supplies a VBO, consistent with gl_guest.c.

Contract references:
[storage and component precision](https://registry.khronos.org/OpenGL-Refpages/es2.0/xhtml/glRenderbufferStorage.xml),
[deletion and retained attachments](https://registry.khronos.org/OpenGL-Refpages/es2.0/xhtml/glDeleteRenderbuffers.xml).
The existing in-tree ScummVM-derived framebuffer Vulkan backend is reused with
its retained MIT licensing; no donor checkout or SDK is modified.

Evidence: verification.json color_renderbuffer_candidate. Host graphics tests do
not exercise this native-only backend; all results here are isolated shadPS4
execution, not physical PS4 or Roblox rendering.

Next: separate depth/stencil object storage from color-owned private depth in
ps4gl-framebuffer-vulkan.h. Shared renderbuffers must retain their contents across
FBO/color attachment changes. Add compatible framebuffer/render-pass caching,
attachment completeness, depth occlusion and stencil pixel tests. RGB565 needs
correct absent-alpha behavior (clear/draw/blending/readback), not just a format
label on RGBA storage. Only then register the client-facing entry points. Exact
low-bit quantization, resource-failure injection and physical hardware remain
unverified; the current RGBA formats intentionally use higher component precision.
