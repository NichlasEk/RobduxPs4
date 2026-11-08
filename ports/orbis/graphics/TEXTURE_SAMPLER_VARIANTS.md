# Texture build diagnosis and sampler-variant retention

## Bounded diagnosis

`/data/cordial-trace-texture-builds` enables at most 64 cache-miss metadata
records per off/on transition, including borrowed render-target views. No pixels
are logged. Remove the marker to stop; remove then recreate it to rearm.
`PS4GL_TEXTURE_BUILD` in the emulator stderr log records object name/revision,
format, dimensions, volume depth, mips, render target, filter, result, actual
upload indicator, allocation bytes and elapsed microseconds. The phase records
for tiled mip/volume builds split allocation/setup, packing and finishing work.
Tracing is off by default and reads no extra clocks while disabled. Logging
windows must not be accepted as FPS controls.

Diagnostic-only run-qak56k7_ uses two bounded traces after world warming in
Horse Trials. Exactly 128 records were emitted. Source 44 is GL_RG8, 128 wide
with 8192 stacked CPU rows: native 128x128x64, one level, 4,194,304-byte native
allocation. All 20 sampled uploads have different revisions; median build time
is 4,690 us. Thus this is changing content, not just cache pressure. Sources 2
and 5 are 1x1 GL_RGBA8; each appears 18 times with one unchanged revision and a
256-byte allocation. Median times are 255/239 us. Four other groups borrow
render-target views without allocating/uploading texels (about 1 us median).
These timings include tracing effects and are diagnostic, not a controlled gain.

Run-qak56k7_ renders the world, verifies movement and automatic release, and
completes its 360-second observation, teardown and finalizers with exit zero and
runner/display cleanup. All trace/cache markers are removed. The standalone
Orbis probe has no Cordial MCP endpoint; existing private file-control scripts
supply input and captures. Raw logs, captures and proprietary inputs stay local.

## Retention policy experiment

The original retirement/admission predicate requires the full texture/sampler
key to match the base GL texture. A sampler-object override intentionally differs
from those base filter/wrap fields. Consequently a valid immutable snapshot can
be discarded every frame although its texels and revision have not changed.
A minimal host reproduction admits zero bytes with an alternate filter, then
4096 bytes with the matching base filter.

`/data/cordial-texture-sampler-variants` enables an experimental content-only
retention predicate: sampler present, same texture name/revision/render-target
identity, live source pixels, and not deleted. Render-target/borrowed-view owners
are still excluded. Normal cache lookup ALWAYS compares the complete key,
including min/mag filters and wrap S/T/R; this experiment does not substitute
one sampler for another or mutate queued storage. Existing pin counts, byte/slot
limits and eviction rules apply. Content mutation, deletion and source generation
changes invalidate old variants. Disabling restores the original predicate at
the next profiling frame boundary; completion then retires unmatched variants.
The frame log records `texture_sampler_variants` and policy changes reset windows.

96 host tests pass, including variant admission/full-key lookup, content change,
deletion, rollback and pinned old-generation lifetime. The texture policy suite
also passes ASan/UBSan. Native run-_6de74dt with Vulkan validation passes the full
fixture, including exact sampler pixels and repeated frames: after warming,
base policy creates one clamp variant/frame while the candidate creates zero.
Existing mutation/deletion/queued snapshot tests run under both policies.
Exit zero, guest pass and runner/display cleanup complete.

## Game controls

Run-wqujzv4z holds FIFO/60 Hz, 1280x720, optional GPU packed caching, 128 MiB
textures and uniform-detail timing fixed. Skip-prefix-zero stays disabled.
Each policy change gets 15 seconds of warming and 45 seconds of pointer input
at 10 Hz. The first partial timing interval is discarded; no captures, builds
or movement overlap accepted windows.

| Variants | Frames | FPS | Builds/frame | Texture ms/frame | Retire textures ms/frame | Frame ms min/median/max |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Off | 540 | 12.730 | 3.004 | 5.683 | 0.625 | 72.228 / 79.195 / 87.746 |
| On | 570 | 13.250 | 1.000 | 5.033 | 0.234 | 68.374 / 75.569 / 81.155 |
| Off | 510 | 12.000 | 3.004 | 6.065 | 0.644 | 71.664 / 81.734 / 126.627 |
| On | 600 | 13.437 | 1.000 | 5.067 | 0.232 | 70.018 / 74.430 / 80.555 |

Build rates use endpoint deltas of cumulative counters divided by end-frame
difference, not sums of cumulative values. Frame-time min/median/max summarises
30-frame interval averages, not individual frames. Paired observed FPS changes
are +4.08%/+11.97%; aggregate rates are 12.365/13.345 FPS (+7.93%). Presentation
also changes 14.30/12.50/14.27/12.32 ms/frame and the second off interval has a
large outlier, so do not attribute every FPS difference to the policy. The
repeatable removal of two uploads and ~0.4 ms texture retirement is direct
evidence. No budget/slot rejects occur; the second off window has one eviction.
This remains an opt-in candidate, not the 30 FPS acceptance result.

Post-window captures verify rendering and forward movement with variants on;
automatic key release is acknowledged. A final bounded trace has 64 build
records: 13 volume uploads and 51 borrowed render-target views, with no uploads
for the two unchanged 1x1 textures. The 13 volume phase records have medians
270 us allocation/setup, 3876 us packing and 173 us finishing. These trace
windows follow movement and are excluded from FPS comparisons. The tiled pack
includes the destination clear; do not confuse this with pure copy time.

Next optimise volume packing, not stale-content reuse or just allocation. The
current thin uploader loops tile, then depth, then row/pixel, repeatedly jumping
between 64 slices. Test slice-major traversal and larger contiguous row chunks
against the existing per-texel OpenGNM oracle, including the actual 128x128x64
shape, odd edge tiles, mip padding and guards. Oracle-backed byte equivalence
and native volume pixels must precede repeated game controls. Donor sources
remain untouched. Frame-overlap lifetime prerequisites remain outstanding.


Tested native ELF hashes (candidate and phase tracing):

- client_probe: `27aaeffaf6e89d782b8a9090362e5253496c98501df9f97a00202941735e7027`
- integer_vertex_probe: `becfb2f8198670470f7bc9566b665274a34e769ce57a0ebf2ee83c41a9e86d2b`

The game comparison run is run-wqujzv4z. Its world capture shows a slow-connection
warning; report this limitation alongside timing variation. The earlier source
44 trace identifies actual repeated content changes, so retaining old revisions
is not a valid solution for the dominant volume build.

Run-wqujzv4z completes its 600-second observation, activity teardown and guest
finalizers with emulator exit zero and runner/display cleanup. All temporary
trace and cache-policy markers are removed. Local measurements are
`build/sampler-variants-{0,1,2,3}-measure.json`; captures are
`build/frame-split-sampler-variants-{world,before,after}.png`. Diagnostic-only
artefacts use `build/texture-build-trace-*`. No physical PS4 test or new PKG.
