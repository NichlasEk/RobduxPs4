# Renderbuffer integration candidate

The isolated renderbuffer_probe registers eight candidate GL entry points into
its own NDK guest table. They are deliberately absent from gl_exports.inc and
ps4glGetProcAddress: the production client still stops at glBindRenderbuffer.
Color and independently owned depth/stencil storage are now verified below.
RGB absent-alpha behavior remains before ordinary GLES export and client loading.

## Color foundation (previous increment)

Implemented in the first increment:

- Separate renderbuffer object namespace, lazy creation on bind, binding/size/
  format/component queries and bounded name allocation (32 records).
- RGBA4 and RGB5_A1 color formats backed by actual RGBA8 storage; component queries
  report eight bits. RGBA8 is also accepted by the candidate. At this stage
  RGB565, depth and stencil storage were explicit errors. The depth/stencil
  follow-up below supersedes that restriction; RGB565 is still unsupported.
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

## Shared depth/stencil storage (current increment)

DEPTH_COMPONENT16, STENCIL_INDEX8 and packed DEPTH24_STENCIL8 now select an
independently owned D32_SFLOAT_S8_UINT Vulkan image. Queries report the chosen
32-bit depth and/or 8-bit stencil precision. Renderbuffers retain image
references across framebuffer/color changes. Storage replacement creates a new
image generation; deleted objects retained by other FBOs keep the old generation.
The 64-slot image pool shares the existing GPU target budget. Framebuffer
combinations cache color/depth image pairs and are retired at the existing
completed-frame boundary before either image is destroyed.

Only attached aspects are cleared/tested/reported: a depth-only image does not
activate its physical stencil component, and a stencil-only image does not
activate physical depth. The legacy private depth path and default framebuffer
keep both aspects. GL/EGL regression fixtures still pass.

Attachment queries return the real type/name, with errors leaving output intact.
Completeness checks validate format and matching dimensions; reads and texture
copies reject incomplete framebuffers. The current Vulkan pass needs a color
attachment and a single depth/stencil image. Depth-only FBOs and simultaneous
separate depth and stencil images therefore report FRAMEBUFFER_UNSUPPORTED;
one packed object attached to both points is supported. This is a documented
combination limit, not fabricated completeness.

The extended NDK fixture checks depth occlusion and stencil masks through GPU
pixels, shared contents across two FBOs, deletion/name reuse, packed simultaneous
aspects, incomplete read/copy rejection, and attachment queries. Three final runs
pass. Independent controls force depth or stencil comparisons to ALWAYS and fail
at renderbuffer_depth_guest.c lines 46 and 66 respectively, with wrong pixels and
GL_NO_ERROR; the existing skipped-clear control still fails line 22. Evidence:
verification.json shared_depth_stencil_candidate. The official client still
refuses relocation at glBindRenderbuffer; no physical PS4/gameplay evidence.

Additional contract references:
[attachment queries](https://registry.khronos.org/OpenGL-Refpages/es2.0/xhtml/glGetFramebufferAttachmentParameteriv.xml),
[framebuffer completeness](https://registry.khronos.org/OpenGL-Refpages/es2.0/xhtml/glCheckFramebufferStatus.xml).

Next: implement RGB565 absent-alpha behavior for clear, draw/blend, readback and
copies. The pinned native driver marks R5G6B5/B5G6R5 as FMT_TEX_ONLY in
ScummVM-PS4/.tools/opengnm-stack/vulkan-ps4/src/vk_ps4_format.c; just changing the
Vulkan color format is not a supported route. A higher-precision RGB store must
preserve logical destination alpha=1 while retaining shader source alpha for
blending. Test these independently before adding the shared GL exports. Separate
DS image combinations, depth-only FBOs, allocation-failure injection and physical
hardware remain unverified or unsupported as described above.
