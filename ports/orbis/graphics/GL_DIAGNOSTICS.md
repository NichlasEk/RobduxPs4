# Real-client GL negotiation and shader diagnostics

The explicit `--client-gl-diagnostic trace` runner option traces dispatch without
changing capabilities. `--client-gl-diagnostic gles3` additionally overrides only
GL/GLSL version strings and GL major/minor queries. This is a deliberately false,
user-authorized diagnostic experiment, never GLES3 conformance or rendering
acceptance. Without the staged opt-in file, dispatch and versions are unchanged.
The same native binary supports the control and experiment.

Cordial's Linux MCP cannot attach to these standalone Orbis executables. The
existing isolated emulator runner is therefore extended; no client disassembly
or injected game code is involved. Missing providers remain missing, errors
remain errors, and capability limits/extensions are not invented.

Typed wrappers are generated from the pinned NDK GLES3 header intersected with
our exports. Regenerate using:

```sh
python3 ports/orbis/graphics/generate-gl-diagnostic.py \
  /opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include/GLES3/gl3.h \
  > ports/orbis/graphics/gl_diagnostic_wrappers.inc
```

`SHADER_WORK` records the elapsed microseconds inside `glCompileShader` and
`glLinkProgram`, excluding the wrapper's source capture and diagnostic output.
Link timing includes native program import. Summed call times are not a
measurement of launch-to-first-frame latency or proof of physical PS4 speed.

On 2026-11-21 two isolated shadPS4 runs of the 0.25 diagnostic configuration
completed 682 compile calls and 41 link calls each. Compile totals were
10012.289 and 9460.055 ms; link totals were 1649.796 and 1831.332 ms.
Both menu/fallback startup checks passed, as did all 106 port host tests.
The native heap quarantine and graphics tracing remained enabled. Logs are
local under `build/shader-timing-profile-{1,2}`. The standalone Orbis harness
was used because the Linux Cordial MCP does not control this emulator build.

The baseline GL compile path discards its validation SPIR-V and retains source;
linking consumes source pairs and attribute bindings. No persistent shader
cache was added in this measurement change. A cache must preserve compile
validation and link interface semantics, including bindings and compiler
version, before a cold/warm comparison can establish a benefit.

### Opt-in compile cache and loading view prototype

The subsequent prototype stores successful validation SPIR-V and its log. It
compares the complete translated source, shader stage and compiler translation
unit build stamp; checksum, length and format failures are misses. Linking is
unchanged. Enable only for controlled same-build tests by creating
`/data/cordial-shader-cache-enabled` and the private directory
`/data/cordial-shader-cache`. Remove the marker to disable it. Clear this private
cache when changing compiler libraries: the current build stamp is not a full
dependency fingerprint. Slots are bounded to 2048 per stage (collisions evict).
Cached shader sources must remain local and must never be committed.

The first cold/warm pair (`build/shader-cache-{cold,warm}-1`) measured 10914.093
and 6176.497 ms across 682 compile calls each; linking took 1881.067 and
1782.096 ms. This preliminary pair is not a startup-latency or hardware claim.
All 107 host tests pass, including cache corruption and build-mismatch misses.

Create `/data/cordial-loading-progress` for the startup loading view. It draws
on the existing graphics owner using Vulkan clears, counts completed compile
calls and stops before the first client draw. The blue activity bar is not a
percentage: the final number of shaders is not known in advance. Loading
presents are excluded from client presentation counters. The first visually
verified capture is `build/shader-cache-cold-4/loading.png`; menu/startup checks
passed. These emulator harnesses use private Xvfb displays and bounded memory;
the Linux Cordial MCP cannot control this Orbis executable. No physical PS4
package was replaced for these cache experiments.

LOOKUP records identify unwrapped legacy/extension entry points. BEGIN/END record
scalar arguments, pointer addresses and the current sticky GL error; tracing does
not consume errors. These are per-call observations, not proof that each END
error originated in that call. The separate raw-fd log is serialized, capped at
65,536 records (initial experiments used 10,000), and marked TRACE_LIMIT when capped. Shader compile records report
the actual compiled status. The first failed source per stage is saved separately
for local replay. All captures stay in ignored build profiles; no client sources,
APK or raw client logs are committed. Capture files are opened with mode 0600.
The runner records hashes, byte counts, encoding validity and trace truncation.

## Measurements

- `run-obr2trvk`: trace-only control reaches extension/version queries, then the
  original GLES3 requirement; lifecycle passes, no frame.
- `run-yu0gqr_2`: initial override reaches real shader compilation. First fragment
  (1,687 bytes) and vertex (2,908 bytes) fail the bounded declaration parser.
- Host replay reproduces the first fragment rejection before correction.
- `run-v3_97z8g`: removing unused type declarations permits that fragment; the
  first vertex still fails because its UBO contains 192 vec4 elements.
- `run-zrtxvd4s`: both corrections allow 32 real shader compilations. Of 48 compile
  attempts, 16 fail and are deleted. The 49th create fails with GL_OUT_OF_MEMORY
  because all 32 shader slots hold successful shaders. No program link or draw
  call is observed. This is a diagnostic failure, not an application pass.
- First remaining shader failure uses a cube sampler with `textureLod`. The
  current translator renames cube samplers for atlas sampling but rewrites only
  legacy `textureCube` calls; modern explicit-LOD sampling is not implemented.
  Do not substitute implicit LOD or claim correct cube mipmapping from a compile.
- Earlier capability queries also expose missing MAX_SAMPLES, MAX_DRAW_BUFFERS,
  MAX_VERTEX_TEXTURE_IMAGE_UNITS and anisotropy queries. No values were fabricated.

The trace disambiguates the later client OutOfMemoryGraphics message: in the
final experiment the error already exists at glCreateShader, before the following
source call. It does not establish host memory exhaustion or excessive source
size. Earlier capped traces cannot establish the full sequence.

## Bounded production corrections

The original source is still parsed by glslang before translation. A standalone
struct declaration can be discarded only if its exact type identifier occurs
nowhere else. At most 64 declarations are removed; used types retain the strict
existing ABI. Original-language errors still fail. Independent fixtures cover
unused arrays/large declarations, used unsupported arrays, malformed unused
structures and supported used scalar structures.

Explicit std140 block array declarations now allow up to 256 elements (previously
128). Default uniform arrays are unchanged. Runtime reflection still enforces the
existing 8 KiB block storage limit, strides, offsets and overlap checks. This
allows the observed 192-vec4 block without enlarging buffers or altering queries.
The GPU test exercises both the existing two-element case and the 192-element
case, reads its last element, checks exact block size (3,136 bytes including the
matrix), mutates the source before completion, and verifies red/green readback,
range failures and deletion. A 257-element declaration is still rejected.

Local source replay (no proprietary input in repository):

```sh
build/orbis-loader-host/graphics/shader_probe --compile-file fragment LOCAL_FILE
build/orbis-loader-host/graphics/shader_probe --compile-file vertex LOCAL_FILE
```

See verification.json `gl_client_diagnostics` for final hashes and test runs.
Physical PS4 and the first Roblox image remain unverified. Next work is proper
cube explicit-LOD sampling with pixel-level tests, then shader storage/lifetime
capacity derived from real-client usage. Do not raise production GLES versions.

Final verification: 76 host tests, 1,885 Rust tests in each debug/release profile
(38 ignored per profile), release build, and five native graphics/compiler probes
pass. The normal client lifecycle control also passes with the GLES3 gate intact.
Release build retains warnings in untouched Rust code. A short integer deadline
and a parallel renderbuffer run that lost its X connection failed; the longer
integer run and isolated renderbuffer repeat passed. Those failures are retained
in the evidence, without claiming their causes have been repaired.

The later [shader storage increment](SHADER_STORAGE.md) supersedes the fixed
32-object limitation and advances the real-client diagnostic run to texture
initialization. The measurements above remain historical controls.

## Link status and native import failures

PROGRAM_LINK records the owned program's actual pipeline status, attached stage
IDs, binding count and bounded info log immediately after glLinkProgram. GL error
alone cannot indicate link success. This reads internal bridge state without
calling glGetError or altering the client's program/error state. Native import
failures name the phase (interface, reflection, module, layout or pipeline), and
glLinkProgram preserves that reason. No shader sources are added to these logs.

After the shared-file fix, run-ocdnkgjn still faults at the same worker PC.
Unauthenticated run-s_q6dy4m isolates program1's native graphics-pipeline failure:
VS compiles, PS returns unsupported resource (PSBC result7). Later programs link
and observation completes. The relationship to the worker fault is unproven.
Host82/82 and native GPU run-bn7xoau6 pass after the diagnostic change.

The run-sjr43fdw general trace reached its record limit before the worker fault.
Link history therefore also goes to cordial-program-links.log, bounded separately
at4096 events with LINK_TRACE_LIMIT marking exhaustion. It does not consume GL
errors. Control run-21jrcggn with a temporary16-record general limit retained42
links independently and completed startup. The ordinary262144 limit was restored
and the client rebuilt. This improves evidence, not application behavior.
