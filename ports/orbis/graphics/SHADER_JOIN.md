> 2026-11-21 update: the prior MRT compile restriction is superseded by
> [four-target MRT rendering](MRT.md). Historical results below are retained.

# Joined-client shader gaps (2026-10-30)

The Cordial identity control and growing program table are in ccbc622. They
reach Zoo Tycoon, but partial geometry and a later clear failure remain.
This pass changes the bridge/compiler, not proprietary shaders or engine code.

## Sixteen samplers

The client rejects sampler location 8 with the old eight-slot translator.
Expanding the translator alone fails native fixture run-kzfwjl6b: descriptor
layout rejected. The donor Vulkan validator allowed only binding numbers 0..15.

The initial tested binding map was default UBOs 0/1, named UBOs 2..7,
samplers 8..23 (24 bindings, 1792-byte table). The final map reserves UBOs 0/1,
named UBOs 2..15 and samplers 16..31: at most 32 bindings, texture bindings
below 32 and UBO bindings below 16, with a 2304-byte set resource table. The private PSBC adaptation extends only the texture-binding guard;
UBOs remain in the original 256-byte bank. The compiled descriptor address
formula and donor archives stay unchanged. This avoids overlapping the uniform
bank with the texture bank. No descriptor arrays or arbitrary bindings added.

Reflection, descriptors, uniform setters and synthesized rectangle/cube size
uniforms use the new map and accept two-digit sampler slots. The native fixture
uses all 16 samplers plus a named uniform block, including cube sampler slot 15.
Run-vc3hoi92 passes: exact RGBA 120,0,8,255 for both cases, with Vulkan validation.

## Point size and uniform arrays

Vertex gl_PointSize is preserved through compilation. Triangle pixel tests
pass with an explicit value of 7. This does not add point primitives: GL_POINTS
remains explicitly unsupported by the draw boundary. Run-fhw6wmx8 passes.

The client next reports uniform arrays of length 512; the parser's old limit
was 128. Constant/direct array declarations now accept at most 512 elements;
reflection and updates still enforce byte bounds. Default uniform storage grows
from 8192 to 16384 bytes per stage. A test reads indices 0,255,511 and a scalar
after the array, checks out-of-range location lookup, and also uses 16 samplers
and a separate named UBO. Run-lpm1m5ob passes, exact RGBA 120,64,8,255.

## Remaining compiler failures and joined run

Run-jubxbszf reduces the startup failed shader names to five: SmoothClusterVSUnified,
GrassVSUnified, SmoothClusterShadowVS_, SmoothClusterDepthVS and CloudsReprojectFilterFS.
There are 40 startup failures across variants (39 integer typing, one second
fragment output). Earlier run-0v5he9zb had 17 distinct failed names; raw failure
counts across contexts are not a comparable metric.

Run-6ucd8qc3 confirms the uint * const int errors originate in original GLSL
validation, before rewriting. No numeric suffix repair or blanket cast is applied.
The language support difference remains to be isolated against a matching GLES
control; the known working Linux control uses Vulkan. Khronos documents signed
to unsigned implicit conversions in EXT_shader_implicit_conversions, requiring
ESSL 3.10, so that is not justification to silently relax our ES300 input:
https://registry.khronos.org/OpenGL/extensions/EXT/EXT_shader_implicit_conversions.txt

CloudsReprojectFilterFS needs a second vec2 fragment output at location 1.
Full multiple-render-target support is still absent; ignoring the output would
silently produce incorrect rendering. Original-language and declaration failures
remain explicit, with token/type/shape diagnostics rather than shader bodies.

## Target inventory

Run-jubxbszf reaches the joined scene but aborts at glClearBufferfv. New diagnostics
identify slot=32, limit=32, resident=30409536, requested=2081152, budget=268435456:
the fixed target inventory, not the byte budget, is exhausted. Raise metadata
slots to 128; GPU allocations remain lazy and the byte budget is unchanged.
Run-mk8l_gi1 passes the complete native integer-vertex fixture, including 40 live
independently cleared targets read back in reverse, the 16-sampler/cube cases
and 512-element arrays, with Vulkan validation requested and cleanup complete.
The first two attempts at the new fixture used the raw completed-frame readback
instead of the synchronous bridge entrypoint; they failed and are not evidence
of a driver fix. The corrected test uses the same readback boundary as the client.

Run-6ucd8qc3 enters a real play session at 89.56 seconds. Later capture requests
time out and observations remain at 200 presentations while polling continues.
No fresh joined image was obtained in this run; the last acknowledged capture
shows Home. No target-capacity rejection or RBXCRASH is seen at this point.
This is a remaining stall, not stable gameplay evidence. Physical PS4 untested.


## Client-facing reflection

The bridge still intercepted glGetActiveUniform/glGetProgramiv with an obsolete
second implementation. It used the old sampler binding offset and did not handle
all backend uniform types. Its program lookup also used the global ceiling
instead of the allocated table size. Remove the duplicate and dispatch to the
backend, which already hides translator-private uniforms and exposes full types.
The native fixture now compares every compiled program's dispatched enumeration
against the backend's metadata. Run-1xy_0xz0 fails before the fix: cube reported
as 2D (0x8b5e instead of 0x8b60). Run-cr2qlv_s passes afterwards.

Real run-rapwn88g enters Zoo Tycoon, provides fresh HUD/partial-geometry and
player-menu captures, consumes menu/resume input, and finishes its 300-second
observation normally (guest_pass=true, emulator_exit=0, cleanup_complete=true).
Observations progress through 716 presentations. No RBXCRASH, target-capacity
rejection or Vulkan VUID found. This one run improves on the previous stall;
it is not complete scene rendering or repeated stability proof.

## Explicit integer-dialect comparison

All 40 captured failed shaders declare ES300 with no extension directives
(header metadata only inspected). An independent tiny EGL/GLES driver control
on NVIDIA 615.78.08 rejects uint * int under ES300, accepts uint * uint, and
accepts the mixed expression with the explicit conversion extension. Local
glslang requires ES310 for the extension. These are synthetic shaders, not engine
source inspection; the client MCP cannot submit standalone compiler fixtures.

New opt-in runner mode --client-gl-diagnostic gles3-integer-conversions uses
marker value 2. Default gles3 and normal bridge mode remain strict. In this
experiment a leading ES300 version line becomes ES310 with
GL_EXT_shader_implicit_conversions required. Full frontend validation still runs;
no operand casts, arithmetic replacements or suppressed parse errors are used.
The ordinary Vulkan GLSL450 lowering then provides the defined conversion rules.
This changes the source dialect (including __VERSION__), not merely a flag on
an otherwise identical language, and does not advertise general ES310 support.

Native run-nwmb149g passes the full fixture: strict mode rejects the synthetic
mixed expression; opt-in scalar/vector signed-to-unsigned multiplication produces
correct pixels, including negative wraparound, alongside 16 active samplers.
The mode is reset before later strict tests. Real-client run-d4caao1q reduces startup failures to eight: seven terrain
variants reject the seventh named UBO; the one MRT cloud shader remains.
After joining, a draw hits the 128 MiB frame payload budget (771 snapshots,
119399910 bytes already accounted, 96141312 reserved upload bytes, 85 pages).
The final test configuration raises the byte/page ceilings to 256 MiB/256,
with allocations still lazy. This does not prove physical PS4 memory capacity.

The seventh-block failure motivates using all 14 named slots in the existing
256-byte UBO resource bank. Indexed GL UBO binding points grow from 8 to 16.
Run-4qtxx3el caught the initially missed indexed-binding limit. Run-q8nx4nng
passes all native tests after fixing it. A stronger final test uses distinct
256-byte-aligned ranges for all 14 blocks, plus all 16 texture slots and mixed
integer arithmetic, so accidental aliasing to one block changes the pixels.


Final descriptor/range regression run-iza_umu5 passes with Vulkan validation
requested and cleanup complete. Run-q0037qi6, with the final map and integer
mode, has only CloudsReprojectFilterFS failing at startup; no remaining terrain
shader compilation errors. It reaches a Replicator at 88.9s and passes the 300s observation with cleanup
complete (runner termination -15). Fresh capture build/ubo14-joined-final.png
shows HUD and sparse geometry, still mostly black. No allocation rejection,
RBXCRASH or VUID found. Keep startup compilation distinct from correct rendering.


Joined draw tracing: run-6ntc_eao also completes its 300s observation with exit 0.
The startup GL trace exhausted its line budget before the relevant scene. An
explicit /data/cordial-gl-trace-reset marker now rearms that bounded trace at
a frame boundary without truncating the prior log. Real validation records
TRACE_REARM frame=204 and subsequent draw calls. Many joined draws return
GL_INVALID_OPERATION, independently of the now-reduced shader compile failures.
Next diagnostic run-0x3_bt20 distinguishes vertex-source, viewport and UBO-range
rejections; no source data or authentication payload is added to those messages.


The draw rejection is now measured: run-0x3_bt20 reports UBO blocks requiring
8176 bytes while the client binds 256/512/1024-byte slices from a valid 128KiB
ring buffer. The old full-declaration check rejects the draw regardless of which
array entries it actually uses. The joined trace uses one draw buffer and no
secondary attachment; the cloud MRT compile failure does not alone explain
these observed draw failures.

GLES3 leaves undersized uniform-block backing undefined (section2.12.6), unlike
WebGL2's required draw error. The bridge now chooses bounded zero-tail backing:
copy min(declared size, bound range size, remaining buffer bytes) into the already
zeroed per-draw GPU snapshot. Never copy neighbouring ring-buffer data. Missing,
mapped and out-of-buffer-offset bindings remain errors. This does not claim
that an application's out-of-range reads become valid portable GLES.
Reference: https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf

The native fixture declares an 8KiB block but binds only its first vec4, with
nonzero canaries immediately outside that range. It samples both the beginning
and far end of the zero tail while using the supplied prefix. Run-6f_b1loa fails
before the change (black instead of expected pixels, GL_INVALID_OPERATION).
Existing short-matrix cases now verify pixel results with zero padding; missing
bindings and far out-of-buffer offsets still fail. Run-b9h6wjrm passes the full
native fixture with Vulkan validation and complete cleanup.


Real short-range run-auodo1lr passes300s, exit 0 and cleanup complete, with no
allocation rejection, RBXCRASH or VUID. Fresh build/short-ubo-joined.png shows
grass, trees, animals and zoo buildings where previous captures had sparse
shapes. Terrain/sky are still black. Rearmed trace identifies remaining rejected
RGBA8 ETC2/EAC immutable storage (0x9278), followed by zero-size sampled textures,
and unsupported cube-face glCopyTexSubImage2D calls. Those texture paths are next;
one optional cloud MRT shader still fails startup compilation.

## Cube-face copies

`glCopyTexSubImage2D` now copies completed RGBA8/RGB10_A2 framebuffer pixels into the
selected allocated cube face/mip, using the same packed CPU storage as cube
framebuffer attachments. This is synchronous readback, not a native GPU cube
subview transfer. The display image handle is retained across submission and
its top-origin rows are reversed; offscreen rows retain GL order. Destination
bounds, source bounds, unsupported formats and feedback remain checked.

Native control `run-nvu6lcs2` fails at the first cube copy before the fix.
`run-txy7wjcy` passes the complete integer-vertex GPU fixture with Vulkan
validation: all six faces, base plus mip3, display orientation, out-of-range
copies and separate read/draw binding preservation. Intermediate tests exposed
continuation after Finish and display image lifetime mistakes; both are fixed.
The standalone Orbis probe has no Cordial MCP endpoint, so this uses the existing
run-emulator/control-client platform harness. ETC2/EAC and cloud MRT remain open.

The first real replay (`run-qq6hpm_t`) joins at 75.6 s and captures scene objects,
but its cube copies still return GL_INVALID_OPERATION: the actual cube storage
uses RGB10_A2 (0x8059). The implementation now preserves raw 10-bit values between
matching formats and converts normalised components when crossing RGBA8 and
RGB10_A2. The GPU fixture additionally checks 257/513/769 colour components,
which cannot survive a round-trip through 8-bit storage. Source tests use immutable
storage, matching the client; mutable RGB10_A2 allocation is not added here.

Final native `run-4gl5ncgv` passes the full fixture with Vulkan validation and
cleanup complete. Real `run-h5go029n` joins at 56.6 s and its first trace window
contains 71 successful cube copies and no cube-copy errors. Fresh
`build/cube-copy-packed-joined.png` shows the live scene, still with black
terrain/sky and incomplete materials. A successful copy is not proof that the
entire lighting pipeline renders correctly. The earlier RGBA8-only real replay
completes 300 s with normal exit 0 and cleanup complete.

Final real run completes its 240 s observation successfully (runner termination
-15, cleanup complete). The rearmed trace totals 82 successful cube copies with
zero copy errors. Menu opens in fresh build/cube-copy-packed-menu.png, Resume
input is consumed, and presentations continue to 445 (13 input events). No VUID,
RBXCRASH or allocation rejection was found. ETC2/EAC upload errors and failed
draws remain; no complete rendering, long-term stability or physical PS4 claim.
