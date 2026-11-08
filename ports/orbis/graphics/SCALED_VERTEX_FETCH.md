# Scaled native vertex fetch

> Lifecycle correction: the deferred-flip marker and cached profile flag did
> not prove the native swapchain mode after a game join. A later audit found
> synchronous submit/wait counters in these runs despite that flag. The measured
> CPU/FPS controls remain recorded results, but they do not establish behaviour
> with effective deferred flips throughout. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md)
> for the recreated-display fix and repeated controls.

The default-off `/data/cordial-native-vertex-fetch` marker now also uses native
USCALED/SSCALED conversion for unnormalised byte/short float shader inputs.
This targets the 2.49/2.48 ms conversion category identified in
VERTEX_PACK_SHAPES.md. Normalised and integer native formats remain supported.

The shared packer/pipeline decision selects explicit 8/16-bit formats. Cordial's
generated command overlay translates the new scaled formats using the existing
UNORM shape and GNM scaled channel type. It preserves the donor's component
swizzles and buffer range/stride checks. Other formats still use the original
conversion function. No donor source/archive or general image-format tables
change. Immutable snapshots, widened row stride, offsets, three-component
padding, cache policy separation and owner retirement remain unchanged.
Missing components, divisors, constants, scalar override and unsupported types
retain CPU fallback. Removing the marker restores CPU conversion.

104 host tests and real-packer ASan/UBSan pass. Cargo release/full serial
workspace tests pass. Native Vulkan-validation run-vki7083p passes 64 scaled
pixel checks (four source types, four widths, off/on/off/on), in addition to
normalised/integer cases and divisor/default fallbacks. Unsigned single-component
inputs use their maximum, not zero, to distinguish scaled from normalised
fetch. Signed minima, maxima, unaligned input, nonzero VertexID and cache-sized
payloads are checked. Guest pass, exit zero and runner/display cleanup pass.

Exact tested ELF SHA256:

- client_probe.elf: `39ea0c3f14a2cd5c2ba6d192954d549bfca5504dfb52ac59934634eb96e7f0ac`
- integer_vertex_probe.elf: `10b74e9849844af2509dbbdfa20bebf40cf7e26f14bba0a63f3dd298c09733b3`

## Fixed-width snapshot copies

The native path now dispatches once per attribute to one of eight fixed
source/output byte-width pairs. Padding remains zero; a separate suffix loop
writes zero rows when instance count exceeds the per-vertex row count. This
replaces the two variable-sized memcpy calls emitted per vertex in the initial
build, without changing layout or cache keys. The fixed-copy build passes all
104 host tests, ASan/UBSan, and native Vulkan-validation run-7sx6dmfk including
an 8,193-instance draw with 8,192 per-vertex rows. Native guest pass, exit zero
and runner/display cleanup pass. Cargo release and full serial workspace tests were rerun successfully after
the fixed-copy refinement.

Final fixed-copy ELF SHA256:
- client_probe.elf: `14ecc90ebf2424c79657c4e3f54d6b3db6ef34a5a79ea6e9a8f154b5d031d820`
- integer_vertex_probe.elf: `ffd013dead01efc44ea59c4262dbcbc2dbae0c1627aa0a93ecf05f5a997ff209`

## Initial implementation control

Run-c8or4hye, before fixed-width copy dispatch: off/on/off/on windows produced
19.603/19.491/18.982/19.369 FPS, with pack 11.813/9.027/10.243/9.536 ms/frame.
Native source bytes rise from zero to about 518/525 kB/frame. Packing improves
in both pairs but FPS does not improve consistently. Roughly nine GPU cache
uploads (~0.89 MB) and 186 hits occur each frame.

The four accepted windows completed (840/870/840/840 frames). The subsequent
optional detailed window exceeded the runner's normal 600-second observation;
its input command timed out after teardown. This was not an emulator crash:
guest pass, observation/finalizers/teardown, exit zero and cleanup all pass.
Its late 240-frame diagnostic tail showed zero scaled CPU conversion, 0.499 ms
float conversion, 3.152 ms exact/raw copying and 3.805 ms GPU-cache binding.
That tail is not a complete controlled window. The planned movement capture was
not reached, so this initial run alone does not establish movement validation.
All markers were removed by the series finalizer. The final build is measured
in a separate run; do not compare absolute FPS across these sessions.

## Final fixed-copy controls

Run-t6g5yqgo: four warmed 45-second off/on/off/on windows, 10 Hz input,
15-second warmups, first partial rows excluded. Pipeline, deferred flip,
snapshot pool, owned texture transitions, GPU packed cache, 128 MiB texture
cache, sampler variants and uniform detail stay enabled. Pack detail is off
in all four windows. No builds or captures overlap accepted windows.

| Native fetch | Frames | FPS | Pack ms/frame | Draw ms/frame | Present ms/frame | Native source bytes/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| off A1 | 870 | 19.893 | 10.777 | 25.198 | 12.664 | 0 |
| on B1 | 870 | 19.961 | 8.622 | 22.163 | 15.975 | 476361 |
| off A2 | 870 | 19.831 | 10.045 | 23.898 | 14.016 | 0 |
| on B2 | 870 | 19.893 | 8.149 | 21.972 | 15.663 | 479578 |

Pack savings repeat (2.156/1.896 ms); draw time also falls, while present wait
increases. Draw counts stay about 422–424/frame. The small FPS difference is
not a meaningful progress claim toward 30 FPS. Retain default-off for combined
experiments, not as a default FPS win. These windows compare CPU conversion to
native fetch plus fixed copies; they do not isolate fixed copies from the first
implementation across sessions.

Post-window captures confirm rendering and W movement with automatic release.
The optional post-movement detail window was interrupted by normal observation
shutdown; it is not a complete controlled window. Its final 240-frame tail
shows zero scaled CPU conversion, 1.569 ms exact/raw copies, 0.435 ms float
conversion, 1.067 ms prefix zeroing and 1.738 ms GPU-cache binding. The changed
view and incomplete window prevent comparison to accepted FPS controls.
Full 600-second observation, guest finalizers/teardown, emulator exit zero and
runner/display cleanup pass. All ten experiment markers were removed.
Raw results/captures stay local under `build/scaled-fixed-*`; initial candidate
results remain under `build/scaled-fetch-*`. Rollback is removal of the native
fetch marker (CPU conversion), or the pre-change a03a1003 commit.

Next: combine this verified CPU reduction with completed GPU-cache allocation
reuse under the current two-owner pipeline, and test prefix-zero suppression
separately. The initial run still made about nine fresh GPU-cache allocations
per frame. Reuse was previously measured in the older single-owner renderer;
that is not proof of a current combined FPS gain. Preserve owner pins/budgets,
keep repeated same-scene controls, and do not promote before measurements.
No physical PS4 test; the 30 FPS gate is still unmet.
