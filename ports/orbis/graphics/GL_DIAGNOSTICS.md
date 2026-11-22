> 2026-11-21 update: the prior MRT compile restriction is superseded by
> [four-target MRT rendering](MRT.md). Historical results below are retained.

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

The cache stores complete successful legacy compilation results, before any
preprocessing/validation, and both stages of linked legacy shader pairs.
Original sources, stages, compatibility mode and ordered attribute bindings are
part of the key. Compiler libraries and translation sources are fingerprinted
by SHA256; unrelated rebuild timestamps no longer invalidate the cache.
Checksum, length, input mismatch and format failures remain misses. A missing
or invalid stage of a pair forces a real relink; failed compilation is never
stored as success.

Enable with `/data/cordial-shader-cache-enabled` and the private directory
`/data/cordial-shader-cache`. Remove the marker to disable it. The format change
requires one initial cache fill. Entries remain bounded to 2048 per namespace
(Vulkan stage, original legacy stage/mode, linked pair stage/mode); collisions
evict and can still cause recompilation. Inputs over 64 KiB bypass the cache.
Cached shader sources must remain local and must never be committed.
`SHADER_CACHE` reports cumulative hits, misses, successful writes, write errors,
legacy preprocessing calls, actual Vulkan compiles and actual pair links.
The loading number counts completed calls, including cache hits.

The independent `complete_shader_cache` host test starts a fresh process and
checks zero preprocessing, compilation or linking for its warm fixture. It also
checks binding/mode changes and invalid source rejection. One measured host run
was 122.839 ms cold versus 0.329 ms warm; this is not a console startup claim.
On physical 0.43, warm startup produced a white image and a cache-disabled
control reached the menu. 0.51 fixed a separate PS4 eventfd failure and
completed Quick Sign In with the cache disabled. Warm physical 0.51 remains
untested.

In a 0.51 shadPS4 comparison, the light startup image and short blue line
also appeared with cache disabled. shadPS4 returned ENOPROTOOPT for native
SO_NBIO on local sockets, so the eventfd provider now falls back to fcntl on
that error. With networking enabled in the isolated test profiles, both
runs reached the same signed-out menu. Four displayed screenshots from
5 to 55 seconds after the first client present matched pixel for pixel.
First present was 20.802 seconds after fallback selection with cache off
and 13.914 seconds warm. There were 682 and 12 Vulkan compiles respectively,
with 670 warm hits. Fresh host relinking matched both SPIR-V stages for
all 43 complete cache pairs from this emulator workload.

Historical evidence for the older, translated-source-only prototype follows.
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

### Background compilation

`/data/cordial-shader-worker` opts into one persistent native worker, named
`shader-compile` on Orbis, with a 4 MiB stack. Complete legacy preprocessing, validation, translation and compilation, plus
cache reads/writes, execute there. Source and output storage remain alive until
the worker publishes completion with release/acquire ordering. The owner waits
without holding the compiler mutex and pumps the loading view on its own
graphics thread. This keeps GL compile-result semantics intact: it does not
pretend a pending shader succeeded, skip draws, or allow gameplay to use an
unfinished program. Legacy translation and SPIR-V linking also run on the
worker. Program upload and import stay on the graphics owner. Finalization
joins the worker before finalizing glslang. All compiler API entry points
require one owner; UI callbacks must not reenter the compiler.

### Startup and graphics recreation

The packaged client enables client-startup-progress. After a menu choice the
CPU startup view keeps its existing VideoOut handle and animates while the
client loads and prepares its assets. Its worker is joined before native
graphics takes the display. Vulkan reuses the artwork for graphics setup,
shader processing, linking and waiting for the first frame. Only the current
graphics owner may draw a loading frame and no active or queued client image
is touched. When a graphics owner returns from a looper wait it can pulse the
indicator. If no eligible call runs, the last status image stays visible.
The first client draw ends the loading view for that context. The progress
bar indicates activity. The number counts completed shader calls.

The independent client-session-shader-cache marker enables a 32 MiB
process-local cache for successful legacy validation and linked SPIR-V. Four
entries per bucket limit collisions, and every lookup checks the full input
and mode. It survives EGL/compiler teardown in the same process and never
reuses GPU objects. Fresh starts without disk cache still compile initially.
The session_shader_cache host test checks byte equality and zero compiles,
preprocesses and links after explicitly tearing down and restarting the worker
and compiler. The existing disk cache remains independently opt-in.
Completion signals a condition variable immediately; a 16 ms timed wait only
schedules another owner-side UI check. UI drawing itself is limited to 10 Hz.
On this path `SHADER_WORK` includes waiting and loading-view work inside the GL
call, so its totals must not be presented as pure worker CPU compile time or
compared directly with the baseline's compilation-only totals.

Remove the worker marker for the synchronous control. Cache and loading markers
are independent. `shader_compiler_worker` verifies actual worker/owner thread
identities, result visibility and three shutdown/restart cycles;
`background_glsl_compiler` runs the real compiler's success/error/link tests on
this path. The full host suite now passes 109 tests.

Final same-package runs (`build/shader-worker-v2-*`, package SHA256
`1204444044b7f2c9812f3ae7152ecf7841b31e77bf75b9b0bf304c2d5460f0a1`):

| Profile | Worker | Cache | GL compile-call wall time ms | Whole harness seconds |
| --- | --- | --- | ---: | ---: |
| cold | on | empty | 19015.936 | 49.579 |
| warm1 | on | copied from cold | 12476.506 | 42.623 |
| warm2 | on | copied from cold | 11568.741 | 40.095 |
| control | off | empty | 10032.185 | 42.491 |

Each completed 682 compile and 41 link calls, menu A/B/A/missing/fallback checks
and positive client presentation counts. Whole-harness time includes menu
tests, startup, observation and teardown; it is not launch-to-login latency.
The worker improves UI responsiveness during compilation but still adds cold
startup overhead in this emulator. The warm-cache benefit does not establish
that background compilation itself is faster. The earlier sleep-based worker
also passed but was replaced by completion signaling; logs remain under
`build/shader-worker-{cold-1,warm-1,warm-2,control-1}`.

Visual inspection matters separately: the first `warm1/game.png` showed the
complete login screen, whereas `cold/game.png` showed the Roblox splash and
`warm2/game.png` was an early gray frame. Positive presents alone do not prove
the login view is complete. A further private run with an additional 15-second
visual hold is recorded separately from the timing table.

The longer `shader-worker-v2-visual` run retained positive presentations but
its final capture showed only the background. The matching worker-OFF control,
`shader-worker-v2-visual-control`, showed a complete login UI in `game.png` and
only the background in `game-2.png` three seconds later. Thus missing UI in a
capture is not specific to the worker or evidence of a pending compile. The
underlying rendering/capture issue remains open; this is not a full visual
stability pass. Both sessions were stopped after collecting the evidence.

Status audit: shader 65609 (fragment, 5735 source bytes) is rejected with
`Unsupported declaration` at output location 1 in the original timing baseline,
worker runs and synchronous controls. There are no failed program links in
those inspected logs. A zero GL error does not imply successful shader compile;
the earlier conversational statement of no compile failures was incorrect.
No relationship between this preexisting rejection and the missing UI has been
established, and failed shader compilation is not cached as success.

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
