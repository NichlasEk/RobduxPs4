# Reusing the user's PS4 graphics stack

2026-10-25: enumerated all 97 NichlasEk GitHub repositories with authenticated
read-only requests. All 95 nonempty repository trees were retrieved without
truncation; two repositories are empty. Raw trees stay in ignored
`build/github-graphics/`. This is a complete repository/path inventory and a
focused review of relevant source, build scripts and handoffs, not a review of
every source line or recursively fetched submodule. Exact candidate revisions
are in `reuse-audit.json`.

## Selected sources

| Repository | Reusable part | Boundary / caution |
| --- | --- | --- |
| [ScummVM-PS4](https://github.com/NichlasEk/ScummVM-PS4) | `compat/ps4gl`: GL state, textures, buffers, GLSL translation/compilation; Vulkan/OpenGNM presentation | Primary GL adapter candidate. Bounded shader interfaces and color FBOs; not complete GLES/EGL. Original bridge code has an explicit MIT alternative. |
| [ut99-orbis](https://github.com/NichlasEk/ut99-orbis) | Native Vulkan/OpenGNM/PSBC stack, direct native graphics bridge, memory and presentation work | Useful driver/platform base. Local handoff records physical 120-frame clear/present evidence, not Roblox compatibility. |
| [Doom3-Ps4](https://github.com/NichlasEk/Doom3-Ps4) | Driver capability checks, depth targets, cubemaps, shadow sampling, shader and pixel probes | Candidate for missing 3D features. Check exact patch baseline and physical/emulator scope before merging. |
| [Halo_PS4](https://github.com/NichlasEk/Halo_PS4) | Runtime shader path, geometry shaders, readback, queue/range handling | Game-specific paths need separation from reusable driver code. |
| [SonicUnleashedPS4](https://github.com/NichlasEk/SonicUnleashedPS4) | Broad shader/texture/depth probes and GPU timing/copy work | Handoff records hardware-rejected copy experiments; do not copy every patch indiscriminately. |
| [AVP-PS4](https://github.com/NichlasEk/AVP-PS4) | Integration of the ScummVM PS4GL/native stack in another engine | Build/source companion references the shared stack rather than containing a separate GLES implementation. |
| [Descent-PS4](https://github.com/NichlasEk/Descent-PS4) | PS4GL/native-stack integration and source/relink companion | Local handoff records a user-accepted physical release. Preserve its tested artifact; do not modify sibling checkout. |
| [SeriousSamPS4](https://github.com/NichlasEk/SeriousSamPS4) | Native Vulkan engine integration using Doom3 archives | Source engines are submodules; not a ready-made GLES adapter. |
| [MickeyAndDonaldCollection-PS4](https://github.com/NichlasEk/MickeyAndDonaldCollection-PS4), [EutherDrive_PS4](https://github.com/NichlasEk/EutherDrive_PS4), [QuackShotPS4](https://github.com/NichlasEk/QuackShotPS4), [mech3ax_PS4](https://github.com/NichlasEk/mech3ax_PS4) | Presentation, texture/shader build and smaller renderer examples | Useful integration references; narrower than Roblox's GL requirements. |

The local ScummVM tree has unrelated modifications. Imported files were read
from Git revision `e588202f229e2ba91a6d7c050cfcbdb5b6782e9d`, verified against
GitHub's current tree and byte-compared with the selected local files. No sibling
files were edited. `ps4gl/ORIGIN.json` records file SHA-256 values and the license.

## Decision and concrete integration

Use the existing PS4GL -> Vulkan -> OpenGNM/PSBC path as the primary graphics
candidate. The previous Piglet/Mesa investigation missed this already available
stack. Mesa remains only an unimplemented alternative; no Mesa dependency was
added. A generic lack of Vulkan on PS4 must not be inferred here: these projects
already contain a native custom Vulkan implementation.

For the inspected Roblox library, 61 of its 74 direct GL imports appear in the
PS4GL procedure table. This is a source-name comparison, not semantic proof.
The 13 names still absent from that table are:

- `glBindRenderbuffer`, `glDeleteRenderbuffers`, `glGenRenderbuffers`,
  `glFramebufferRenderbuffer`, `glRenderbufferStorage`
- `glClearDepthf`, `glCompressedTexSubImage2D`, `glGenerateMipmap`
- `glGetActiveUniform`, `glPolygonOffset`, `glReleaseShaderCompiler`
- `glTexParameterf`, `glTexParameterfv`

The 17 direct EGL imports also need a real context/surface adapter. GLSL
translation and PSBC must accept the actual client's shaders. Texture formats,
depth/stencil targets, thread ownership and presentation need targeted checks.
Dynamic GL lookups may expand this list. Do not register success stubs for these.

The first imported component is the MIT compiler wrapper and legacy translator.
An optional standalone probe links the existing pinned glslang compiler build:

```sh
cmake -S ports/orbis -B build/orbis-loader \
  -DCORDIAL_SCUMMVM_ROOT=/path/to/ScummVM-PS4
cmake --build build/orbis-loader -j4
python3 ports/orbis/run-emulator.py --emulator /path/to/shadPS4 \
  --probe shader_probe
```

The build root must already have the compiler artifacts produced by ScummVM's
`scripts/build-ps4-glslang.sh` (Orbis) or `scripts/check-ps4-glslang.sh` (host).
The existing toolchain/cache configuration is retained by the commands above;
use the normal documented host/Orbis configure commands for a fresh build.
This optional integration does not yet provide a clean-room dependency build
within Robdux. Compiler sources are pinned to
`fa9c3deb49e035a8abcabe366f26aac010f6cbfb`, with the sibling's Orbis pool-allocator
patches. Its current implementation requires one compiler owner, not concurrent
arbitrary guest compiler calls. The target archive hash is in verification.json.

Host and Orbis probes compile/link an original GLES GLSL 1.00 shader pair with
attributes, matrix uniforms, a sampler and varying data. SPIR-V retains requested
attribute locations 3 and 7. Invalid syntax and incompatible varyings fail;
compiler teardown/reinitialization passes twice. Host outputs pass `spirv-val
--target-env vulkan1.0`. Removing API attribute bindings fails the negative
control. Sixteen host tests pass with the optional integration enabled.

The shader-only probe proves runtime source-to-SPIR-V compilation. The newer
GPU fixture below additionally exercises PSBC compilation, drawing and readback.
Neither establishes EGL, physical PS4 behavior or Roblox startup. The shader-only milestone did not register GLES for the client; the current
provider integration is documented below. Missing interfaces remain work
against measured behavior.

## NDK GLES/GPU integration milestone

The pinned MIT import now also includes GL state/shader/buffer/texture/FBO code,
the Vulkan backend and frame/display owners. It is not copied from the dirty
sibling worktree. All 27 imported files still match their recorded Git content.

`gl_probe` creates the native display/context and registers the actual GL
functions needed by our NDK-built guest. The guest compiles/links GLSL ES 1.00,
uploads a VBO and renders a triangle into an RGBA8 texture framebuffer. Two
synchronous glReadPixels calls verify red then green center pixels, blue corners,
alpha 255 and surrounding canaries. Both final emulator runs pass. Removing the
draw fails case 8; keeping stale uniform color fails case 9. This validates the
GPU/ABI path for this fixture, not arbitrary Roblox shaders or GLES conformance.

The inherited readback routine requires completed recording. Our boundary submits
and waits for pending drawing before calling it; the next draw presents/releases
the completed owner and starts another frame. Context, compiler and queue are
currently owned by one main thread. A bounded EGL adapter is now described in EGL.md; multi-thread context
lifecycle is still unsupported. The shared provider integration below now registers this table for the client.

```sh
python3 ports/orbis/run-emulator.py --emulator /path/to/shadPS4 --probe gl_probe
```

Only this GPU probe enables `GPU.readbacks_mode=2` (Precise), following ScummVM's
pinned-emulator runner. Default-mode CPU readback returned stale data and failed
the same pixel checks; changing presentation alone did not repair it. The JSON
report records the mode; this says nothing about physical-console readback.

Native dependencies additionally require the existing sibling archives
`.tools/opengnm-stack/vulkan-ps4/libvulkan_ps4.a`,
`.tools/opengnm-stack/opengnm/libopengnm.a`, and
`build/scummvm-2026.4.0-vulkan/bridge/libpsbc-scummvm.a`. Their exact hashes are in
verification.json. They have not been freshly rebuilt from source in Robdux.
No source or archive in another checkout was modified. Missing APIs listed above,
EGL integration and full client startup remain the next work.

## GLES float entry points

The local bridge now supplies glClearDepthf, glTexParameterf and
glTexParameterfv, plus the depth-clear glGetFloatv query. These reuse native
state; the pinned imported files remain unchanged. The GLES guest checks depth
clamping and fractional depth, invalid enum values (negative, NaN and large
float), then performs the existing two-frame draw/readback. The native probe
independently checks the stored depth, min/mag filters and wrap state before
teardown. Removing the wrap call fails the native state check while pixels still
pass; removing the fractional depth call fails guest case 14. Both positive
runs pass; exact reports are in verification.json under gles_float_adapters.

This closes three of the 13 direct client GL names absent from the imported
proc table. The original audit remains a record of upstream capabilities;
ten of those names still need implementation. The bridge still inherits the
backend's limited set of texture filter/wrap modes. The bounded EGL adapter is now described in EGL.md, and
the optional real-client provider is registered as described below.

## Linked-uniform queries

The local bridge provides glGetActiveUniform and the GL_ACTIVE_UNIFORMS /
GL_ACTIVE_UNIFORM_MAX_LENGTH queries using PS4GL's linked metadata. Internal
translator fields are excluded. Array names include [0], lengths exclude the
terminator, and invalid requests leave result storage unchanged. Semantics are
based on the Khronos GLES2 glGetActiveUniform reference. The NDK GPU fixture
verifies a mat4, vec4 and float[2], truncation, zero capacity, invalid requests,
and name-to-location resolution; the matrix and array are then uploaded and used
in the GPU draw. Two final runs pass; a native implementation reporting array
size 1 fails case 21. See gles_uniform_reflection in verification.json.

This adds a fourth of the original 13 absent direct GL names; nine remain.
General shader conformance, inactive-uniform elimination and other reflected
types are not established by this fixture. Polygon offset requires pipeline
changes beyond storing GL state and remains unimplemented.

## Shared native provider and real-client dependency walk

The optional native build now exports the actual PS4GL proc entries and local
adapters through cordial::gl_symbols(), shared by gl_probe and client_probe.
There are 135 non-null entry points; this count is not a conformance score.
The client probe initialises graphics, registers libGLESv2.so and checks that
unimplemented glGenRenderbuffers still fails lookup. Two emulator attempts then
refuse the official local client at libEGL.so. A build with registration disabled
again refuses libGLESv2.so. The GPU fixture also passes with this shared table.
No client constructors or JNI_OnLoad ran; host remains without native graphics.
Reports and exact artifacts: verification.json native_gles_client_provider.

## Native EGL lifecycle (current)

See [EGL.md](EGL.md) for the bounded native display/context/window lifecycle,
NDK GPU tests, negative controls and unsupported features. The current client
diagnostic registers EGL/GLES and a dependency-only OpenSLES library, then
refuses close during relocation, before constructors.
The [native-window/JNI Surface bridge](../runtime/WINDOW.md) now connects window
references to the EGL owner and has two-cycle emulator GPU evidence. Client
activity delivery and physical-console behavior remain unverified.


## GitHub refresh and remaining feature map (2026-10-25)

A second authenticated read-only enumeration retrieved all 97 repositories and
all 95 nonempty recursive trees again; no response was truncated. The two empty
repositories are Apothictech_YT and NecFj-rr (HTTP 409). Only RobduxPs4 changed
relative to the earlier inventory. All twelve selected donor revisions above
remain current. Raw responses and focused committed-source searches are in
ignored `build/github-graphics-refresh/`; `reuse-refresh.json` records revisions.
This inventories every repository's paths, not every line or external submodule.

Concrete source review narrows the next graphics work:

| Missing behavior | Existing source to reuse | Remaining integration and check |
| --- | --- | --- |
| GLES renderbuffer storage and attachment | ScummVM `compat/ps4gl/ps4gl-framebuffer-vulkan.h:53-105` already allocates optional D32_SFLOAT_S8_UINT image, view and framebuffer attachment | Add GL object ownership, format/dimension checks, attachment lifetime and completeness. Test depth occlusion and stencil pixels independently of color. Existing internal depth allocation is not a GLES renderbuffer implementation. |
| Polygon offset | Halo `platform/ps4/vertex_draw_probe.c:867-870` maps enabled offset, slope and constant into Vulkan rasterization state | Add GLES state and pipeline-key handling; verify the current driver applies bias using overlapping geometry and opposite-sign controls. The source mapping alone does not prove GPU bias. |
| Mipmapped textures | Doom3 `patches/ps4-native/vulkan-ps4.patch:1625` onward supplies CPU-owned static mip-chain tiling/upload; Halo `platform/ps4/texture_bridge.c:166` creates images with multiple levels | ScummVM texture allocation currently uses one mip level. Expand storage, views and sampler behavior before implementing generation; check known colors at different LODs. Doom3's reviewed helper is bounded to RGBA8, one layer, at most 1024x1024 and 11 levels. Uploading existing levels is not mipmap generation. |
| Compressed texture subupdates | ScummVM `compat/ps4gl/ps4gl-s3tc.inc` is an existing decompression reference | Implement format/block alignment, offsets, bounds and updates to CPU/GPU contents; compare unaffected border texels. No ready-made entry point was found in the focused donor search. |

Keep ScummVM PS4GL -> Vulkan -> OpenGNM/PSBC as the main route. The source-level
map above is an integration plan (INFERRED), not new runtime evidence. Existing
NDK GPU fixture results remain the rendering evidence. At audit time the real-client
loader stopped at AMediaCodec_delete before constructors. The subsequent codec
milestone moved that stop to ldexp; see ../codec/README.md. The scaling adapters
moved it to __sF (../runtime/SCALING.md); the legacy stdio adapter moves it
to longjmp (../runtime/STDIO.md). The jump provider subsequently reaches atan
(../runtime/JUMPS.md), and the trig adapters then reach in6addr_any
(../runtime/TRIG.md). The address constant now resolves and relocation reaches
exp (../runtime/MATH-POLICY.md). Graphics reuse alone
cannot make this client start.

## Color renderbuffer integration follow-up

The existing managed color path now backs an isolated renderbuffer object
candidate, verified with real NDK GPU clear/draw/readback and retained-attachment
lifetime checks. See [RENDERBUFFERS.md](RENDERBUFFERS.md). This does not yet
complete the depth/stencil row above: those images remain color-owned private
storage and need independent object ownership before shared GLES export.

The subsequent shared-depth increment introduces independent D32/S8 image
ownership and color/depth framebuffer combinations. NDK GPU tests now verify
depth and stencil contents across FBO switches and name reuse, with separate
negative comparison controls. RGB565 remains the next gap: the pinned driver's
format table permits it only for textures, so color-target alpha semantics need
explicit integration rather than a format substitution. See RENDERBUFFERS.md.

The RGB follow-up uses RGBA8 backing with persistent hidden alpha=1, verifies
source/destination-alpha blending and both copy paths, and registers the eight
renderbuffer functions in the shared provider/proc table. The real client now
reaches glGenerateMipmap. The mipmap row above is the next implementation path;
current one-level uploads/views/samplers must all change, not just GL generation.

The first mipmap increment now reuses bounded OpenGNM surface/texel addressing
from Doom3 for immutable tiled images, and verifies five distinct GPU-sampled
levels through implicit derivatives. No donor or SDK files were changed.
Generation and normal GLES texture integration remain pending; see MIPMAPS.md.
Explicit shader LOD bias exposed a separate PSBC import failure.
