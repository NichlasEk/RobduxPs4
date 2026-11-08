# Vertex conversion cost partition

> Lifecycle correction: the deferred-flip marker and cached profile flag did
> not prove the native swapchain mode after a game join. A later audit found
> synchronous submit/wait counters in these runs despite that flag. The measured
> CPU/FPS controls remain recorded results, but they do not establish behaviour
> with effective deferred flips throughout. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md)
> for the recreated-display fix and repeated controls.

`cordial-profile-pack-detail` now partitions the existing `pack_convert`
interval into float, narrow normalised/scaled/integer, wide normalised/scaled/
integer, and divisor work. These are children of `pack_convert`, itself nested
under packing/draw. Do not add parent and child timings. The same start/end
clock readings feed the parent and one child; no extra clock reads are added.

Cumulative per-category output bytes exclude cache hits and prefix zeroing.
Missing-component rows count attribute rows where the source has fewer
components than the shader; this is not a count of unique mesh vertices.
Counters update only with timing and pack detail enabled. Exact-copy/native
fetch paths remain in `pack_exact`, constants in `pack_constant`. Divisor takes
precedence over type classification. Turning detail off freezes these counters;
subtract same-policy window endpoints rather than treating totals as rates.

104 host tests and real-packer ASan/UBSan pass, including detail-off and grouped
counter checks. Cargo release/full serial workspace tests pass. Native
Vulkan-validation run-q8xlop33 passes, with guest pass, exit zero and runner/
display cleanup. No packing or rendering policy changes in this diagnostic.
The standalone Orbis probe has no Cordial MCP endpoint; the established private
file-control harness supplies input and captures without compositor injection.

## Repeated Horse Trials diagnosis

Run-i_eja32m uses the established stable-yard view, 10 Hz pointer input,
15-second warmups and 45-second windows with first partial rows excluded.
Only pack detail changes. Pipeline, deferred flip, snapshot pool, owned texture
transitions, GPU packed cache, 128 MiB texture cache, sampler variants and
uniform detail stay enabled; native vertex fetch stays off. No builds/captures
occur in accepted windows.

| Detail | Frames | FPS | Pack ms/frame | Convert ms/frame | Scaled narrow ms/frame | Float ms/frame | Normalised narrow ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| off A1 | 840 | 19.625 | 9.313 | disabled | disabled | disabled | disabled |
| on B1 | 870 | 19.705 | 8.920 | 3.033 | 2.493 | 0.491 | 0.0496 |
| off A2 | 840 | 19.633 | 8.313 | disabled | disabled | disabled | disabled |
| on B2 | 870 | 19.741 | 8.291 | 3.018 | 2.478 | 0.491 | 0.0493 |

Scaled narrow conversion accounts for about 82% of conversion time in both
windows, writing about 1.816/1.813 MB per frame, with no missing-component rows.
Float expansion writes 0.453/0.454 MB and has about 28,208/28,297 missing-component
attribute rows/frame. Normalised narrow writes 0.149/0.148 MB. Wide integer and
divisor categories are zero. Prefix zeroing costs 1.191/1.181 ms and exact copy
1.093/1.083 ms; these are separate children of pack execution, not additions to
its inclusive total. The small rate changes do not establish an FPS improvement
or precisely bound instrumentation overhead. Draws vary about 430–437/frame.

Rendering and W movement are visually verified; automatic release acknowledged.
A slow-connection warning is visible in both post-series captures. No account
or network-policy changes were made. This is diagnostic evidence, not proof of
stable server/network behaviour. All nine experiment markers were removed.
Full 600-second observation, guest finalizers/teardown, emulator exit zero and
runner/display cleanup pass. Raw logs/windows/captures remain local under
`build/pack-shape-*`.

## Next optimisation

Extend native fetch to unnormalised byte/short float inputs via USCALED/SSCALED,
keeping current immutable layout and CPU fallback. The donor buffer-format
compatibility code supports those GNM channel types, but its Vulkan lookup table
lacks scaled entries. Adapt only Cordial's generated command overlay: map the
explicit narrow scaled formats to an existing corresponding shape and change
its channel type, retaining byte-width/range guards. Validate signed extremes,
all widths, nonzero VertexID, cache-policy switches, defaults/divisors and
native pixels before repeated game off/on controls. This follow-on is not yet
implemented; even eliminating all 2.5 ms would not by itself prove 30 FPS.

Exact tested ELF SHA256:

- client_probe.elf: `4d40891765905eba8a08724fdd3668ff000f0289d3d36b6fa17e2f6dd84b9067`
- integer_vertex_probe.elf: `a0cc0c8b3edc71c8ae95bdab5a99696d0d9ee7c958db3083e8d20eb7f4b3c266`
