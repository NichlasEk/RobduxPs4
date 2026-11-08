# Performance gate before a physical PS4 test

The target is approximately 30 FPS in the tested shadPS4 scene before moving
to a physical PS4 test. This gate is not yet met. It is an emulator acceptance
criterion, not a prediction of console performance.

## Combined completed GPU reuse (2026-11-08)

COMBINED_GPU_REUSE.md holds native fetch on and tests allocation recycle:
19.855/19.756/19.936/19.748 FPS, with 1.517/1.472 ms packing savings but no
FPS gain. Ten fresh GPU-cache allocations/frame become reuse, with no budget
or fallback growth. Rendering/movement and full 720-second teardown pass.
Typed fallback and prefix suppression remain off; the next candidate combines
these existing CPU-saving options. Do not claim 30 FPS from component timings.

## Scaled native fetch with fixed copies (2026-11-08)

SCALED_VERTEX_FETCH.md records repeated packing savings of 2.156/1.896 ms in
run-t6g5yqgo. FPS off/on/off/on is 19.893/19.961/19.831/19.893; present wait
grows. Native, host and movement checks pass, but this is a component-time
saving, not a meaningful FPS gain. Keep opt-in and test combination with
completed GPU-cache allocation reuse. The 30 FPS gate remains unmet.

## Conversion cost partition (2026-11-08)

VERTEX_PACK_SHAPES.md identifies scaled narrow integer-to-float conversion as
2.493/2.478 ms/frame, about 82% of conversion time, in repeated detail windows.
Normalised narrow costs only ~0.05 ms. Next implement and validate scaled GPU
formats. Detail off/on/off/on rates 19.625/19.705/19.633/19.741 are diagnostic,
not an optimisation gain. A slow-connection warning appears after the series.
The 30 FPS gate remains unmet.

## Native narrow vertex fetch (2026-11-08)

NATIVE_VERTEX_FETCH.md records a validated default-off GPU conversion path.
Four warmed windows yield 19.474/19.361/19.795/19.802 FPS (off/on/off/on),
with only about 40 kB/frame handled by native conversion. No measurable FPS or
packing gain; 104 host tests, sanitizer, native pixels and game movement pass.
The larger remaining conversion/copy workload is the next investigation.

## Subsequent CPU experiments (2026-11-08)

Larger transient GPU upload pages were rejected (UPLOAD_PERFORMANCE.md).
SNAPSHOT_POOL.md records a bounded opt-in completed CPU metadata pool: five
allocations/frame become zero and draw wall time falls in both pairs, but
19.735/19.795/19.641/19.897 FPS shows only a small overall difference as present
wait grows. It is retained for controlled combination with a larger change,
not promoted as an FPS gain/default. Next investigate original-format vertex
snapshots/native fetch conversion with the current packing path as fallback.
The prior 22–23 FPS figures below remain measurements of that earlier session,
not a guaranteed floor. The acceptance gate is still unmet.

## Current result: deferred flips with two recording owners (2026-11-08)

The earlier single-owner audit below is historical. FRAME_PIPELINE.md records
independent recording owners and ordered sync, validated at about 18.1 FPS.
DEFERRED_FLIP.md adds an opt-in CPU flip/event split, with a same-image GPU
submission gate and unchanged native safe-render waits. The new comparison is
19.103/22.116/19.558/23.049 FPS (off/on/off/on); aggregate 22.587 FPS on.
Native pixels, ownership/error tests and game movement pass. Both changes
remain opt-in. The target is still unmet; about 44.27 ms/frame remains versus
33.33 ms. The next focus is CPU preparation and resource retirement, preserving
all existing ownership guards. Do not add nested draw/pack/uniform timings.

## Budget before dispatch caching

The last complete off/on/off windows in Horse Trials were
11.483/11.419/11.410 FPS at 10 Hz input; the attempted second on window hit the
observation deadline and is excluded. A representative off window is about
87.08 ms/frame. Its GPU fence wait is 16.95 ms and queue-present wall time is
8.09 ms. Even treating both as entirely hideable leaves about 62.04 ms/frame,
roughly 16 FPS. This is a conditional budget calculation, not a measured
pipeline speedup or pure CPU-time attribution. Queue present includes CPU work,
and other scheduling/contention is also present in the remaining wall time.

30 FPS means 33.33 ms/frame. Achieving it therefore needs substantial reduction
in preparation/dispatch work in addition to overlap. The measured draw API is
about 34 ms/frame, with packing, uniform preparation and texture handling nested
inside it; parent and child times must never be added together.

## Overlap prerequisites found in the source audit

There is still one frame command buffer/fence. Recording snapshots, upload
pages and frame lookup indices now move into that submitted owner as one
resource bundle (RECORDING_RESOURCES.md). Reusing either before completion is unsafe. Presentation calls
the donor's blocking sceGnmVideoOutSubmitFlipAndWait. Moving the fence wait alone
has already been measured: it moves to presentation with no established FPS gain.

The donor acquisition bug is now reproduced and corrected in a pinned Cordial
source overlay (see SWAPCHAIN_OWNERSHIP.md). Neither acquisition fences nor
GPU idle can release held images. Successful presentation returns ownership;
flip errors poison the swapchain. Fresh/reset fence labels no longer report
false completion, and CPU acquisition signals are respected by status queries.
Host tests and a native shadPS4 fixture verify the exhaustion/timeout boundary.
This still uses blocking presentation and does not enable frame overlap.
A GPU fence is not sufficient evidence that a displayed image is reusable;
keep native safe-render waits when introducing independently owned frames.

The next pipeline implementation needs independent command/resource slots,
submission-specific completion, and presentation/image ownership. Validate
no reuse before completion, failure cleanup, old GL token semantics, readback,
shared render-target dependencies and actual pixel output before enabling it
for a game comparison. Snapshot retirement currently also updates texture,
descriptor, query and packed-vertex caches; moving only its pointer is insufficient.

Recording-resource transfer is now wired into submit, resume, presentation and
failure cleanup. The source bundle is emptied; a nonempty destination is never
overwritten. A detached-owner guard prevents context-wide retirement while
submitted handles are elsewhere. Synchronous scheduling remains in force.
This proves transfer and retention, not concurrent A/B retirement.

GPU packed-cache usage now has per-recording pins and completion releases only
that owner (PACKED_RECORDING_PINS.md). Persistent texture-cache borrows now also
carry recording pins; eviction and trim protect referenced slots
(TEXTURE_RECORDING_PINS.md). Color/depth/attachment resources now carry recording
pins too (TARGET_RECORDING_PINS.md), including sampling, barriers and transfers.
Query pools now have exclusive recording pins too (QUERY_RECORDING_PINS.md):
completion resolves the submitted bundle and retirement clears only its own
query state. Pinning precedes reset, including failed begin preparation.
Synchronous readback and program/pipeline mutation must still be guarded across
all owners before overlap is enabled. The emulator does not yet provide the
ZPASS result used by the donor; unavailable results remain unavailable.
Give each recording pins on these owners and release only its pins after its
completion. Prove retiring A cannot touch B's pages, descriptors, borrowed
textures, queries or targets. Then introduce a second recording slot and defer
presentation; the donor queue's shared epilogue buffer must remain owned until
its submission completes. One additional command buffer is insufficient.

Resource retirement now takes an explicit completed bundle
(EXPLICIT_RECORDING_RETIREMENT.md), preserving an active second recording and
its counters in production-code host tests. The bridge now has an opt-in
two-slot scheduler (FRAME_PIPELINE.md); the default remains serial.
An opt-in owned texture-transition path now records barriers after successful
draw preparation, avoiding the per-image queue wait (OWNED_TEXTURE_TRANSITIONS.md).
The serial uploader remains the default and the active-query fallback.

An internal two-owner mode now queues native draw recordings with independent
images, snapshots/pages and fences (TWO_FRAME_OWNERS.md). Fence completion packets
live in each fence's label allocation rather than shared device scratch. Native
readback proves both images and separate resource storage. FRAME_PIPELINE.md
describes the game bridge integration: global sync serials/presentation counts,
deferred flips, ordered drain and automatic selection of owned texture barriers.

The target-lifetime failure case is now covered: depth creation commits and pins
its image before recording a barrier, so a later framebuffer failure cannot
leave a command referring to freed storage. Color creation commits only after
fallible allocation/upload preparation. Collection skips pinned owners and
preserves framebuffer-before-image destruction. Tests cover shared color/depth
pairs, removed GL references, failed framebuffer/upload creation and completion
in either order. These pins do not enable concurrent recordings on their own.

## Measured two-slot pipeline

FRAME_PIPELINE.md records same-process Horse Trials off/on/off/on windows at
13.475/18.097/12.731/18.076 FPS with 10 Hz input. Both on windows use one async
fence per frame, zero pending guards, and near-zero fence wait. Rendering,
movement and full normal teardown pass. Scene draw counts vary; the pipeline
remains opt-in. About 55.26 ms/frame still exceeds the 33.33 ms target.
Present includes retirement: 12.385 ms total contains 8.306 ms queue present
(mostly flip-event wait) and 4.079 ms retirement. Draw 29.208 ms includes packing
11.190 and uniforms 8.644 ms. Do not sum these nested measurements.

## Measured CPU improvement

About 19,500 GL calls/frame repeatedly resolve an invariant procedure name.
The dispatch-cache experiment caches only each typed code address. It preserves
per-call API validation, state changes, pending-work guards and diagnostic
logging. Mutable GL results and resource/context data must never be cached.
A complete same-process off/on/off/on comparison measured 10.971/12.510/
11.129/12.209 FPS, paired gains of 14.03% and 9.70%. Name resolutions fall from
about 19,400/frame to approximately zero after warming. The enabled draw work
still takes about 37 ms/frame; uniform preparation is about 16.7 ms and packing
about 10.1 ms, nested within draw work. Texture frame lookup is about 5.6 ms and
uniform source preparation about 4.7 ms, nested within uniform work. These
remain targets for reducing preparation cost before safe pipeline overlap.
See DISPATCH_CACHE.md for controls and final-build verification. The 30 FPS
gate remains unmet.

## Frame lookup improvement

TEXTURE_FRAME_INDEX.md records a default-on index with full-key checks and
safe retirement. Repeated heavy frame lookup drops from 7–10 ms to ~0.13 ms.
The final 128 MiB/GPU-packed-cache configuration measures 12.34/13.41 FPS with
indexing enabled; other timing groups fluctuate, so raw FPS pair differences
are not all attributable to the index. 64 MiB pressure controls also repeat a
positive change, but repeated texture builds still dominate that configuration.

Remaining work must address draw/packing and safe frame overlap. Earlier
snapshot search is no longer the next large CPU target. Keep the tested cache
and presentation policies explicit; the optional 128 MiB and GPU cache settings
are not both production defaults. The 30 FPS mission remains active.

## Current serial budget after resource ownership refactor

RECORDING_RESOURCES.md records a warmed regression window at 13.991 FPS
(71.47 ms/frame), with 16.69 ms fence wait and 7.49 ms queue presentation.
Even if both could be hidden completely, about 47.29 ms/frame remains
(approximately 21 FPS). This is a conditional upper-bound calculation for that
window, not a measured overlapping pipeline or a pure CPU-time attribution.
Reaching 33.33 ms/frame still needs roughly 14 ms less work beyond such ideal
hiding. Draw preparation is 30.54 ms (packing 9.10 and uniforms 12.65 nested),
retirement 4.35 ms. Preserve these remaining CPU targets alongside ownership
work; enabling two slots alone is not sufficient evidence for the 30 FPS gate.

## Remaining texture construction investigation

The complete packed-pin regression window (run-wf6bjonq, before this texture-pin
change) has about 3.002 new texture builds/frame. Endpoint deltas of cumulative
budget rejects, slot rejects and evictions are all zero. The last sample has
50 persistent entries, 133,554,688 cached bytes and 15 unused entries occupying
29,018,112 bytes under the optional 128 MiB policy. These counters do not support
another cache-budget increase as the immediate solution to those three builds.
Identify source kind, dimensions, revision changes and upload bytes with bounded
profiling before choosing a reuse/copy optimization. Render-target borrowed views
without mip construction do not increment texture_snapshot_uploads in the current
path; mip/volume/cube/ordinary uploads do. This source audit narrows the diagnostic
but does not identify the actual game textures or prove which path dominates.

## Current packing detail and next CPU experiment

The separate pack-detail window in run-bmkn9g_r measures 6.144 ms/frame in
packing execution: 1.436 ms prefix zero-fill, 1.200 ms exact copies and 3.406 ms
conversion (nested timings). The skipped-prefix conversion counter is about
3.045 MB/frame. The source explicitly keeps zero-fill for deterministic
diagnostics while preserving original vertex addresses. An opt-in skip-zero experiment now preserves
original addressing and has native poison/pixel checks for referenced rows,
instance attributes and constants. Repeated warmed off/on/off/on windows measure
12.403/12.670/12.770/12.938 FPS, aggregate +1.70%, with pack time down by
1.719/0.833 ms in the pairs. It remains opt-in; see VERTEX_PREFIX_ZERO.md for
rollback, full timing variation and limitations. Allocation/upload sizes are
unchanged. This is far below the 30 FPS target.

In this session the first on window attributes 5.806 ms/frame to texture
snapshot work, 1.258 ms to uniform source preparation and only 0.054 ms to
uniform layout (nested timings). The second off window still creates exactly
3 textures/frame with no eviction/budget/slot rejection counter increments.
Bounded diagnosis now identifies one changing 128x128x64 GL_RG8 volume (4 MiB
native allocation) and two unchanged 1x1 textures. The optional sampler-variant
retention policy removes the two redundant uploads; repeated controls are
12.730/13.250/12.000/13.437 FPS (presentation and outliers also vary). See
TEXTURE_SAMPLER_VARIANTS.md. The volume still changes each frame; phase medians
are 0.270 ms setup/allocation, 3.876 ms packing, 0.173 ms finishing. Prioritise
thin volume packing traversal/copy granularity and its destination clear over
allocator reuse, uniform layout caching or more texture budget. Keep oracle
byte comparisons and volume pixel tests; never reuse stale revisions.
Recording-specific target/depth/attachment ownership remains the next overlap
prerequisite in parallel with this CPU investigation.



## Slice-major volume packing

VOLUME_SLICE_PACKING.md records default-on byte-identical slice-major traversal
and contiguous row copies, retaining the per-texel oracle and old-path rollback.
Candidate off/on/off/on windows are 12.826/13.333/12.882/13.433 FPS, with texture
work 5.286/3.950/5.219/3.928 ms/frame. The two paired gains repeat (+3.95/+4.28%).
The current path still clears newly allocated destination backing; separate
traces reduce median pack time from 3.941 to 3.097 ms. That phase includes
first-write costs, so low explicit allocation time does not rule out future
benefit from backing reuse. Do not assume all remaining pack time is conversion.

At 13.433 FPS the measured frame is about 74.45 ms. Even hypothetically hiding
all 16.47 ms fence wait and 12.58 ms present time leaves 45.40 ms (~22 FPS),
still about 12.1 ms above the 33.33 ms target. This is a counterfactual budget,
not an achieved overlap gain; some present work may not be hideable. Vertex
packing remains about 11.46 ms/frame in this window and is a larger CPU target
than uniform layout. Continue the target/depth/attachment lifetime work needed
for actual overlap while evaluating further packing reductions. All completion,
query, mutation and queue-epilogue guards must survive a second recording slot.


## Acceptance

Use complete, warmed same-process control windows with input throughout; keep
resolution/presentation/scene policies fixed and report frame-time variation as
well as the average. Exclude transitions, captures, readbacks and timed-out
windows. Verify character movement and release with the enabled candidate.
Repeat gains before promotion, preserve a rollback, and record the exact tested
artifact. Until approximately 30 FPS is demonstrated under those conditions,
do not proceed to physical-console testing on the strength of these results.
