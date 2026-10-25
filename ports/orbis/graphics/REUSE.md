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

This proves runtime source-to-SPIR-V compilation in the new Orbis executable.
It does not prove PSBC compilation, a GPU draw, framebuffer readback, EGL,
physical PS4 behavior or Roblox startup. The real-client diagnostic still lacks
libGLESv2.so. Next: integrate the native GL/Vulkan provider, draw/read back an NDK
GLES fixture, and implement the missing interfaces against measured behavior.
