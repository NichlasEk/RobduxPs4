# Leased draw isolation

The native Orbis client has no Cordial MCP endpoint. These experiments use the
existing run-emulator.py / control-client.py capture path. No engine hooks or
compositor input are involved. Isolation changes the owned GL renderer only.

With --client-frame-profile enabled, write `PROGRAM FRAMES` to the private
profile's data/cordial-draw-omit file. The renderer consumes it once and omits
only that program's GPU draw commands. Validation, uploads and resource
ownership still execute. FRAMES must be1..120 and the program must exist.
`0 0` restores immediately. A lease also expires after60seconds or the requested
number of presentations, whichever is first. Profiling disabled means normal
rendering even if a diagnostic program is retained in context state.

cordial-frame-times.log acknowledges DRAW_OMIT transitions and the number of
omitted draws. These intervals are NOT performance benchmarks or fixes.
Two fixed0600 local files, cordial-draw-vertex.glsl and cordial-draw-fragment.glsl,
capture the attached compiled API shader inputs when available, at most256KiB
each. They are replaced for each request and never committed. These are graphics
API inputs, not decompiled engine code. Missing inputs are reported as zero
bytes, never silently replaced by a previous program's source.

## World-sign isolation

The previous run-29ls1ysx GL trace showed program5 frequently drawing small
indexed quads into the main1280x720 world framebuffer, separately from the
program1/2 screen UI. In run-5kc0_omy, private captures isolate-baseline.png,
isolate-omit5.png and isolate-restored.png show: normal striped signs; empty
sign faces with their frames and screen UI retained; then the stripes return.
This identifies program5's contribution; it does not fix text or show that
all rendering using that program is wrong. The avatar was already absent in
the baseline, so this is not attributed to draw omission.

The120-presentation lease automatically restored after15075 omitted draws.
A repeat12-presentation lease restored after1668 omissions. The explicit zero
request was also acknowledged. No navigation/gameplay commands were issued
during the visual isolation itself.

The API interface uses sparse input locations0/2/4, a24-byte interleaved
position/normalized-byte-colour/float-UV layout, and seven mixed-width varying
values. There are both2D,3D and cube sampler declarations. This motivates a
new owned sparse-input/seven-varying spatial fixture rather than copying the
client shader into tests or guessing a texture-pitch change.

Native run-9j9s0sno passed the existing pixel suite, including an explicit
omission pixel check and the disabled-profiling normal-rendering control.
Further fixture results and client teardown are recorded in HANDOFF.md.
Physical PS4 behaviour is not established.

Final native run-hvdd2j36 passes the full prior suite and192 spatial pixel
checks: ordinary UV, packed `.yw` UV, and independently authored sparse0/2/4
inputs with seven mixed-width varyings, each using both ordinary/projective
sampling at130x66 and256x128. The omission and disabled-profiling controls
also pass. guest_pass/cleanup are true; runner-15 occurs after PASS.
86/86 host tests pass. The live client completed600s with exit0, cleanup and
activity/finalizers complete, and no crash/validation markers. A121-frame
omission request was rejected.

These results narrow the investigation to the actual data and the more complex
fragment/sampler path. They do not prove that every use of sparse attributes,
interpolation, texture storage or mixed sampler types is correct. Next capture
the diffuse texture and packed UVs for a selected affected draw, then compare
fragment sampling; do not rerun generic spatial tests as a substitute.

## Selected draw inputs (2026-10-31)

An optional third integer selects a zero-based draw ordinal within the lease:
`5 1 10` omits program5 for one presentation and captures its eleventh draw.
The default ordinal is0; values4096 and above are rejected. Requests now use
a bounded line parser that rejects trailing junk. The accepted request removes
the old metadata before capture, so an unobserved ordinal cannot masquerade
as a fresh result. A lease may end before a requested ordinal is reached.

The optional callback observes the already validated packed vertex/index data
before upload. It records at most16 indexed UV pairs at float attribute4,
with explicit range checks. It copies only defined CPU shadows of2D samplers,
at most32MiB total per selected draw, into fixed0600 files. GPU-only, volume,
cube and other non2D inputs are reported as unavailable, not fabricated.
Capture occurs only while profiling and explicit omission are both active.
The callback does not change GL error state, texels, indices or packed data.

Private artifacts are cordial-draw-data.txt and cordial-draw-texture-SLOT.rgba.
Each raw image is tightly packed RGBA using dimensions in the metadata; an
image is complete only when bytes equals width*height*4. Source format remains
reported separately (for example R8 has already expanded into the owned RGBA
shadow). Sampler-object overrides are not reflected in the logged texture
filter; this is CPU-source evidence, not effective GPU sampling-state proof.

Real-client run-ri33b1bj sampled ordinals0,10,30,80,160,220 of program5.
Private copies are under ignored build/draw-samples-ri33b1bj/. Slot4 is the
diffuse2D texture: ordinal0 is1x1 white;10/80/220 use the2048x2048 R8 glyph
atlas;30/160 use150x150 RGBA8 avatar images with mip filtering. Atlas and
avatar images inspected visually are intact, not the vertical stripes seen
in world signs. Packed UVs vary in both coordinates. For example, ordinal10
uses a small glyph rectangle rather than a constant V;30 uses a full0..1 quad.
This establishes valid-looking CPU input for the sampled draws only. It does
not prove the GPU snapshot, interpolation or fragment result matches it.
The client completes600s, exit0, cleanup/observation/finalizers complete.

The spatial probe adds a fourth layout whose seven varyings use independent
uniform offsets/scales in both stages. This strengthens the earlier redundant
relations that a compiler may simplify; no claim is made about the exact
post-optimization register count. Native run-zi6sm63u passes all256 spatial
pixel checks and the complete prior suite; guest_pass/cleanup true, runner-15
after PASS.86/86 host tests pass. No rendering fix or FPS improvement is
claimed. The next discriminating observation is the actual GPU draw: uploaded
texture, interpolated UV and fragment sampling, not another generic CPU/RT test.

## Optional host GPU capture

`run-emulator.py --renderdoc-library /absolute/path/librenderdoc.so` enables
shadPS4's existing RenderDoc integration only in the fresh test profile. The
runner writes a private Vulkan layer manifest and records the library SHA256
in results.json. It does not install/register a global layer or preload code
into the guest. Omit the option for the normal control run. This requires a
compatible RenderDoc build; the runner does not download one.

A remote RenderDoc controller can request one frame through `TriggerCapture(1)`.
Keep pumping `ReceiveMessage(None)` until the target exits; immediately closing
the first experimental controller coincided with target exit141 and no capture.
Do not treat an accepted trigger as a completed capture: require the NewCapture
message, the .rdc file, successful replay, and the guest's independent PASS.
Use a separate Xvfb display for qrenderdoc, never host-compositor key injection.
The standalone Orbis guest has no Cordial MCP endpoint.

Capture files contain GPU resources and must stay in ignored private build
storage, especially when capturing the real client. They are diagnostics, not
artifacts for commit or upload. Run replay after the emulator stops so it does
not contend with the measured GPU workload.

RenderDoc1.46 initial verification (2026-10-31): run-1n0yaqhg with the layer
loaded and run-lpherlux with one capture both pass integer_vertex_probe and
complete cleanup. Captured _frame100.rdc is16600801bytes; replay succeeds with
1682 actions and6 textures. The separate failed immediate-disconnect experiment
is run-3u3jwrd5 (exit141). No graphics fix is implied by capture success.

Real-world capture run-1xobzt7_ completed360s normally with cleanup/finalizers.
_frame499.rdc (350208900bytes) replays:569 actions,300 draws,60 textures.
Event900 uses the five-resource world-text shader pair11146/11145. GPU atlas
21922 is intact; post-VS first-quad UVs span both axes. This narrows the sampled
path beyond CPU shadows and vertex packing, but does not establish correct
fragment interpolation or math. RenderDoc1.46 cannot debug the fragment shader:
SPV_KHR_fragment_shader_barycentric / FragmentBarycentricKHR unsupported.
Resource access indices in the replay are not the original bridge sampler
slots. Resource reads before their upload event can legitimately be zero.

## Offline world-text interpolation and sampling experiment

The original fragment shader cannot be stepped with RenderDoc1.46, but pixel
history works. In frame499 of run-1xobzt7_, target10410 is vertically flipped
relative to the final display: raw(950,600) identifies draws2102/2109, and
raw(220,500) identifies1709/1723/1755 among the contributing draws.

`replay-text-diagnostic.py` compares ordinary UV interpolation and explicit
barycentric FMA using two small original shaders, then displays the selected
texture's red channel. It requires the captured pipeline's UV at location0,
a separate 2D image and sampler, and changes all replay draws sharing that
fragment shader up to the chosen event. It is not a general shader replacement
or an in-process plugin. No original shader implementation is copied.

From the repository root, with a compatible local RenderDoc and glslangValidator:

```sh
xvfb-run -a env QT_QPA_PLATFORM=xcb \
  LD_LIBRARY_PATH="$PWD/build/renderdoc-local/usr/lib" \
  ROBDUX_CAPTURE=/absolute/private/frame.rdc ROBDUX_EVENT=2109 \
  ROBDUX_OUTPUT="$PWD/build/new-private-text-experiment" \
  build/renderdoc-local/usr/bin/qrenderdoc \
  --python "$PWD/ports/orbis/graphics/replay-text-diagnostic.py"
```

Output must be a new directory under ignored build/. Image/sampler reflection
indices default to0; override with ROBDUX_IMAGE_INDEX/ROBDUX_SAMPLER_INDEX.
The report records actual descriptor bindings and target format. Binary images
use that native format; do not decode R10G10B10A2 as four8-bit channels.

Verified at event2109: direct versus manual UV outputs differ at28 of921600
pixels, maximum1/1023 RGB step. The red-channel sampling version shows readable
world text/sign contents where the ordinary shader produces stripes. It also
changes colours/opacity/lighting, so it is not a correctness fix. Restoring the
original shader reproduces the baseline byte-for-byte. The rerun with the
tracked harness matches the initial atlas diagnostic byte-for-byte.

This narrows the remaining investigation to the original translated fragment
path, including its own interpolation instructions, coordinates/derivatives,
and red-channel/SDF/alpha processing. The comparison does not establish which
of those computations is wrong. Evidence: ignored build/rd-text-verified/.

## Original shader stepping and duplicated-coordinate control

Native analytic dFdx/dFdy/fwidth/smoothstep coverage checks now pass18816 pixels
in the full integer_vertex_probe, both normal and diagnostic interpolation.
The separate emulator diagnostic patch documented in emulator/README.md disables
explicit barycentric input only for an opt-in fresh-profile comparison. It
retains the stripe defect while making the original shader debuggable.

run-tvlosn4z completes300s normally; frame577 captures the defect. At raw(220,500),
event1413 primitive0 runs a complete755-step fragment trace. Input UV is about
(0.0456793,0.711547), but the diffuse texture sample receives (0.0456793,0.0456793).
The Y input is present, yet the generated sampling vector repeats X.

A local offline control changes five duplicated UV constructions in the generated
shader to use the existing Y component. Poster images and world text recover
with the rest of the original shader unchanged; restoring the resource exactly
reproduces baseline bytes. This is a capture-specific causality test, not a
shipping fix. Native interpolation by itself leaves the stripes present.
Next locate the first bad coordinate in the owned SPIR-V/PSBC-GCN/shad translation
chain. Keep all captured inputs, generated binaries and patched copies private.

## 2026-10-31: strict WQM coordinate component fix

The defect is in the PSBC dependency's NIR texture-coordinate hoisting, before
ACO instruction selection or shadPS4. `build_coordinate()` returned the entire
input vector; its caller extracted component zero for every axis. The owned
`prepare-volume-compiler.py` overlay now returns `nir_mov_scalar(b, scalar)`
to retain the resolved component. Donor source/archive remain unchanged and
the additional source is SHA256-pinned in volume-compiler-origin.json.

Standalone shader_pair_probe now optionally exports bridge SPIR-V and PSBC
with run-emulator.py `--shader-pair-capture`. It is compile-only, not a draw
claim. Four bounded private files are required, chmod0600 on host finalization,
and reported by size/hash. No-capture control run-i6mnrcka passes
with no exports; invalid probe/flag combination is rejected. This probe and
control-client are used because the
native Orbis client has no Linux Cordial MCP endpoint. No engine hooks or raw
client shaders/assets are committed.

Evidence: run-1u2in632 captured correct bridge UV but duplicated X in PSBC GCN.
An isolated Linux build of the adapted compiler reproduced byte-identical
machine code. NIR/ACO stage dumps localized it to coordinate hoisting. A local
host compiler with the scalar fix matches native run-tl9s4u95 byte-for-byte
(fragment PSBC2864bytes). Capture outputs have mode0600, complete cleanup.

The independent asymmetric nearest-texture regression uses divergent flow and
normal/swapped axes. Unfixed run-ajl_kfji fails at pixel(9,1): green144 instead
of16, exactly the X component. Fixed run-h460p0y7 passes all320 pixel checks and
the entire integer_vertex_probe, including18816 derivative/coverage checks.
Both terminate cleanly via runner cleanup; no validation/crash markers.
`cargo build --release` and `cargo test --workspace` pass (1885 tests).

Real client run-8qosilj_ uses the unchanged default shadPS4 binary and the fixed
Orbis compiler. Private session resumes and +1 Speed Dragon Escape reaches a
rendered world with readable labels and textured surfaces. Local screenshots:
build/compiler-stages/world-play.png and world-play-clear.png. This is a new
scene smoke test, not a matched before/after of the original horse-game signs,
a performance measurement, or physical PS4 verification. The360s run completes
exit0, guest PASS, observation/finalizers/cleanup complete, no validation/crash
markers. Revisit that exact
scene before declaring every world-text/material issue resolved.

Subsequent native run-u4ndpib4 verifies the original horse scene with the WQM
fix: chest labels, DESIGN YOUR RANCH, poster contents and Halloween Pack text
are readable in build/horse-fixed-before-w.png. The600second run exits0 with
complete cleanup and no validation/crash markers. No offline shader replacement
is involved. Input/performance evidence is in ../runtime/GAMEPLAY_KEYS.md and
UPLOAD_PERFORMANCE.md; physical PS4 remains unverified.
