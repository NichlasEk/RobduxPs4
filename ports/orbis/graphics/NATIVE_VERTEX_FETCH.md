# Native narrow vertex fetch experiment

> Lifecycle correction: the deferred-flip marker and cached profile flag did
> not prove the native swapchain mode after a game join. A later audit found
> synchronous submit/wait counters in these runs despite that flag. The measured
> CPU/FPS controls remain recorded results, but they do not establish behaviour
> with effective deferred flips throughout. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md)
> for the recreated-display fix and repeated controls.

SCALED_VERTEX_FETCH.md records the later extension to unnormalised byte/short
float inputs and fixed-width raw snapshot copies. The initial measurements
and narrower implementation described below remain historical evidence.

The profiled Orbis marker `/data/cordial-native-vertex-fetch` enables GPU
conversion for normalized byte/short float inputs and byte/short integer
inputs. Default is off. Removing the marker restores CPU conversion and clears
the CPU packed cache; both CPU and GPU cache keys distinguish the policy.
Pending GPU resources retain their existing owner and pins.

Packing and pipeline selection share one format decision. Enabled, non-instanced
arrays with enough source components can retain their original narrow format.
One/two components use matching fetch formats; three use a padded four-component
fetch whose unused lane is zero. Extra source components are ignored. Missing
components, constants, divisors, scalar override, unnormalized float inputs and
unsupported types retain the established CPU path. The driver overlay adds
explicit format byte sizes, preserving range and stride guards. The donor
checkout and archive are unchanged.

This is not zero-copy or compact packing. Immutable snapshots keep their old
32-bit row stride, offsets, allocation size, prefix zeroing and VertexID. Raw
source bytes are copied into those slots with padding. Pipeline variants include
the native formats. This limited step is retained as an opt-in basis for further
experiments, not promoted as an FPS improvement.

## Verification

104 host tests pass; the new real-packer test checks raw bytes, padding,
unaligned sources, bounds/canaries and policy-separated cache entries. Its
ASan/UBSan run passes. Cargo release and full serial workspace tests pass.
Native Vulkan-validation run-5xma50g1 passes byte/short signed/unsigned formats,
component widths 1/2/3/4, normalized float and integer shader inputs, repeated
CPU/GPU policy switches, nonzero first vertex (8189), unaligned sources,
GPU-cache-sized payloads, divisor and missing-component fallbacks. Existing
ownership/readback/reset checks also pass; guest pass, exit zero and runner/
display cleanup are verified. Earlier incremental runs p0vt_vrk/gc2tnu16 pass.

Exact ELF SHA256:

- client: `9fe87ec17dfb2928a78ceb380ded0e9f61bc3e26531a259b0c6a969c2144051d`
- integer fixture: `aa0c6ebf19424ceaa264788b8a571a2c45c1dc79af2c1ad5842346c64e27eafe`
- emulator: `d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476`

## Horse Trials controls

Run-zzmq8ydt, four 45-second windows after 15-second warmups, 10 Hz input,
first partial rows excluded. Pipeline, deferred flips, CPU snapshot pool, owned
texture transitions, packed GPU cache, 128 MiB texture cache, sampler variants
and uniform detail remain enabled. No builds/captures in accepted windows.

| Native fetch | Frames | FPS | Draw ms/frame | Pack ms/frame | Native source bytes/frame | Present ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| off A1 | 840 | 19.474 | 23.511 | 8.215 | 0 | 14.648 |
| on B1 | 840 | 19.361 | 23.662 | 8.358 | 40601 | 13.647 |
| off A2 | 870 | 19.795 | 22.166 | 7.792 | 0 | 14.578 |
| on B2 | 870 | 19.802 | 22.789 | 8.055 | 39330 | 13.951 |

No measurable FPS or packing improvement. Draw counts range about 421–431/frame;
normal scene variation remains. Narrow conversion coverage is small. Rendering
and W movement are visually verified; automatic key release is acknowledged.
All experiment markers are removed after the series. Full 600-second observation,
guest finalizers/teardown, exit zero and runner/display cleanup pass.
Raw evidence remains local
under `build/native-fetch-*` and the emulator run directory. Do not compare this
session's absolute rate directly with the earlier deferred-flip 22–23 FPS run.
30 FPS is unmet; no physical PS4 test.

Next: identify remaining format/conversion and copy volume before expanding the
path. Unnormalized narrow float inputs need scaled native formats not currently
listed in the donor Vulkan format table. Compact snapshots could also remove
padding/copies, but require new layout, range, cache and VertexID proof. Neither
follow-on is implemented by this experiment.
