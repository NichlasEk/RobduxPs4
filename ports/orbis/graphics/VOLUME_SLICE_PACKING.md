# Slice-major thin volume packing

The preceding texture trace identified a changing 128x128x64 GL_RG8 volume:
4 MiB native RGBA backing each frame, with a median 3.876 ms spent in tiled
packing including destination clearing. Retaining stale revisions is invalid.

Slice-major packing is enabled by default. The previous thin uploader visits
each 8x8 tile then every depth slice. The candidate precomputes the checked tile origins and completes one depth slice
at a time. Each local row uses two 16-byte copies only if the oracle confirms
both four-texel groups are contiguous. Partial rows and other permutations
retain per-texel copies. No index formula or donor tile table is replaced.

Eligibility remains DISPLAY_1D_THIN, 32 bits/texel, one fragment and independent
slices. The candidate additionally requires depth > 1 and at most 1024 tiles
in the XY plane. The fixed origin array is 8 KiB; no heap allocation is added.
Other planes use the existing traversal. All local/origin/capacity checks remain;
new origins are checked before candidate writes. Destination clearing, mip
padding, format, byte counts, revision keys and GPU resource lifetimes are
unchanged. Create `/data/cordial-volume-slice-major-disable` to restore the
previous traversal at the next profiling frame boundary. Immutable cached output is byte-identical, so policy
changes do not need to invalidate texture contents. The log records
`volume_slice_major` and resets timing windows at each change.

## Native evidence

96 host tests pass. Native run-94h5p5sj completes the entire graphics fixture
with Vulkan validation, guest pass, emulator exit zero and runner/display
cleanup. Thin packing compares complete output/guard/padding buffers to the
per-texel OpenGNM oracle for both paths, widths 1/7/8/9/31/64/128/257/1024,
depths 1/3 and actual 128x128x64. Odd edges, unsupported contexts, insufficient
capacity and the larger-plane fallback are exercised. GPU volume framebuffer,
writeback, CPU mutation and sampling pixels run with both policies.

The single microbenchmark for 128x128x64 measures 2.017 ms previous traversal
versus 0.626 ms candidate. This excludes the uploader's initial destination clear
and is not a gameplay FPS result or physical-PS4 measurement.

Exact tested ELF hashes:

- client_probe: `8154a701c1c237af49cb7f9c5afc7463e8e4f29c6e822fb50db5a401478961a6`
- integer_vertex_probe: `0edd1480a5b9c1853761881f9d1e024fff95b06b2f4b0a5310b5ffb92491ca2a`

## Initial candidate controls

Run-xjwffwm_ uses FIFO/60 Hz, 1280x720, optional GPU packed caching, 128 MiB
textures, sampler variants and uniform-detail timing held on; skip-prefix-zero
is off. This initial candidate used an enable marker and default-off policy.
Four same-process windows use 15 seconds of warming then 45 seconds of pointer
input at 10 Hz, discarding the first partial interval. No captures, builds or
movement overlap accepted measurements.

| Slice major | Frames | FPS | Texture ms/frame | Draws/frame | Frame ms min/median/max |
| --- | ---: | ---: | ---: | ---: | --- |
| Off | 540 | 12.826 | 5.286 | 429.46 | 72.201 / 78.064 / 84.445 |
| On | 570 | 13.333 | 3.950 | 428.88 | 67.207 / 74.510 / 82.174 |
| Off | 540 | 12.882 | 5.219 | 430.85 | 69.409 / 77.214 / 90.044 |
| On | 570 | 13.433 | 3.928 | 429.97 | 68.893 / 74.425 / 81.700 |

Paired observed gains are +3.95%/+4.28%; aggregate rates 12.854/13.382 FPS,
+4.11%. Texture work falls 1.335/1.291 ms/frame. Frame-time ranges summarise
30-frame interval averages, not individual frame percentiles. Presentation and
fence times also vary; these are scene-specific emulator observations, not a
general guarantee. Builds remain about one/frame (the second off window has
six extra uploads); no cache rejects/evictions occur.

Separate off/on bounded traces at the same position have 13 volume records
each. Median setup/pack/finish times are 269/3941/183 us versus 276/3097/185 us.
The pack phase includes clearing and first writes to newly mapped backing; the
small explicit allocation time alone does not rule out benefit from backing
reuse. These trace windows are excluded from FPS controls. Post-window captures
verify rendering and movement with the candidate enabled; automatic release is
acknowledged. All markers removed. The 600-second observation, activity teardown
and guest finalizers complete with exit zero and runner/display cleanup.

## Final default-on artifact

Native run-7km98ldx passes the full fixture with Vulkan validation, including
an explicit default-on assertion and off/on volume pixel controls. 96 host
tests pass again. Guest pass, exit zero and runner/display cleanup complete.

- client_probe: `450281f8f0a68091f110c1a0f2a45f025d51e29a854d5e4dd2cb4f7749415469`
- integer_vertex_probe: `e38f1b161669a04cb7512152a31be6bc4dea39649186a5c30808d30895e66d6f`

Final game run-izrg9j85 uses the same fixed cache/presentation policies, with
three warmed 45-second on/off/on windows. Default activation and the disable
marker produce the expected logged 1/0/1 policy. Each window has 540 accepted
frames, about 431–433 draws/frame.

| Policy | FPS | Texture ms/frame | Frame ms min/median/max |
| --- | ---: | ---: | --- |
| Default on | 12.996 | 3.815 | 68.862 / 77.494 / 83.863 |
| Rollback | 12.716 | 5.201 | 69.473 / 79.766 / 83.331 |
| Default restored | 13.053 | 3.946 | 67.204 / 75.846 / 91.634 |

Texture work repeats a 1.25–1.39 ms reduction. The on windows are 2.20%/2.65%
faster than this off window; absolute rates and other timing groups vary.
Post-window captures verify rendering and forward movement with default on;
automatic release is acknowledged. All temporary markers are removed. The
480-second observation, teardown and finalizers complete with emulator exit
zero and runner/display cleanup. No new PKG or physical-console test.

Raw local measurements are `build/volume-slice-{0,1,2,3}-measure.json` and
`build/volume-slice-default-{0,1,2}-measure.json`; captures use
`build/frame-split-volume-slice-*`. Neither run meets the 30 FPS gate.



 The standalone Orbis probe has no Cordial MCP
endpoint; existing private file controls supply input and captures. No donor
sources are modified; proprietary inputs, raw logs and captures remain local.
