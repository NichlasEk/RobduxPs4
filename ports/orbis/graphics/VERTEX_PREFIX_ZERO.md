# Unused vertex prefix zero-fill experiment

The private profiling marker `/data/cordial-pack-skip-prefix-zero` opts out of
zeroing the unused prefix of packed vertex uploads. Default remains zero-fill.
The frame log records `pack_skip_prefix_zero`; policy changes clear the CPU
packed cache and restart timing windows. The policy also belongs to cache keys.
Remove the marker to restore zero-fill at the next profiling frame boundary.

Index validation computes the minimum referenced vertex before packing. Original
indices and buffer addressing are unchanged. Exact, UNORM8, typed and generic
per-vertex conversion already start at that minimum. Instance attributes and
constant attributes still initialise their fields from row zero. The allocation,
bound buffer range and GPU upload size are unchanged; unused bytes may retain
previous allocation contents under the experiment. Full-payload diagnostics must
use the default zero-fill policy. `cordial-pack-full-prefix` still restores full
conversion and takes precedence over this experiment.

Native validation poisons mapped uploads with 0xa5 and checks that the two
unreferenced position rows retain that pattern when zero-fill is skipped. Exact
GPU pixels verify arrays/indexed draws, original gl_VertexID, float/short inputs,
scalar/fast conversion, both prefix-conversion policies, instance divisors 1/2
and instances both above/below vertex count. A constant attribute draw also
passes. The full integer fixture with Vulkan validation is run-2g8wsrdp: exit
zero, guest pass, runner and isolated display cleanup complete. 96 host tests
pass. This verifies this fixture in shadPS4, not a physical PS4.

The standalone Orbis probe has no Cordial MCP endpoint. Existing private
file-control scripts provide application input and framebuffer captures; no
compositor input is used. Game run-dr_ki8z7 uses FIFO/60 Hz, 1280x720, the optional GPU packed cache,
128 MiB texture budget and uniform-detail timing. Four same-process windows use
15 seconds of warming followed by 45 seconds of pointer input at 10 Hz. The
first partial timing interval is discarded. No capture or movement occurs in
these measurement windows.

| Policy | Full frames | FPS | Pack ms/frame | Draws/frame | Frame ms min/median/max |
| --- | ---: | ---: | ---: | ---: | --- |
| Zero-fill | 510 | 12.403 | 11.424 | 439.56 | 74.428 / 80.599 / 86.115 |
| Skip zero | 540 | 12.670 | 9.705 | 435.17 | 71.128 / 79.177 / 88.292 |
| Zero-fill | 540 | 12.770 | 11.140 | 434.44 | 67.228 / 78.641 / 90.068 |
| Skip zero | 540 | 12.938 | 10.306 | 434.46 | 69.963 / 76.102 / 83.894 |

Paired observed FPS gains are 2.15% and 1.32%; frame-weighted aggregate rates
are 12.589 versus 12.803 FPS (+1.70%). Pack time falls by 1.719 and 0.833 ms.
The frame-time range summarises 30-frame interval averages, not individual
frame percentiles. Presentation costs vary independently (13.16–13.72 ms/frame
in these windows). This is a small measured improvement in one scene; it does
not establish a general speedup or meet the 30 FPS gate. Keep the experiment
opt-in pending broader reuse/pressure coverage and a default-policy decision.

Post-window captures verify world rendering and forward movement with skip-zero
enabled. The input controller acknowledges automatic key release. Separate
pack-detail windows follow movement and must not be compared to the earlier
camera position as an FPS gain.

Exact tested ELF hashes:

- client_probe: `086f98bd9c81502021dd524a31dd57cd94ae119a1b8f8e0eccef48065fb4c7cc`
- integer_vertex_probe: `b775ad83db8455ff63f96900b55aff2978394f4207818ebbe84518fd7e38205d`

Local measurements and captures are under `build/prefix-zero-*` and
`build/frame-split-prefix-zero-*`; proprietary inputs and raw artefacts stay local.


The separate post-movement detail pair has 630 accepted frames each, about
373 draws/frame. Zero-fill/skip measures prefix 1.098/0 ms, pack execution
5.325/4.282 ms and total pack 7.975/6.709 ms. Exact conversion and generic
conversion remain approximately 1.1/3.1 ms. FPS is 14.964/14.841 while present
rises 11.864 to 12.803 ms; this pair confirms removed CPU work but does not show
a further FPS gain. Parent/child timing groups overlap and must not be added.
The higher absolute FPS after movement is not attributed to the optimisation.

All temporary policy/detail markers are removed. The 600-second observation,
activity teardown and guest finalizers complete; emulator exit is zero and both
runner and isolated display cleanup report success. No new PKG or console test.
