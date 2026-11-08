# Performance gate before a physical PS4 test

The target is approximately 30 FPS in the tested shadPS4 scene before moving
to a physical PS4 test. This gate is not yet met. It is an emulator acceptance
criterion, not a prediction of console performance.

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
that owner (PACKED_RECORDING_PINS.md). Next isolate the remaining dependencies:
queries use global `recorded/pending` flags, texture-cache
retirement can destroy owners borrowed by another recording, and target
collection uses current GL references rather than in-flight references.
Give each recording pins on these owners and release only its pins after its
completion. Prove retiring A cannot touch B's pages, descriptors, borrowed
textures, queries or targets. Then introduce a second recording slot and defer
presentation; the donor queue's shared epilogue buffer must remain owned until
its submission completes. One additional command buffer is insufficient.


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

## Acceptance

Use complete, warmed same-process control windows with input throughout; keep
resolution/presentation/scene policies fixed and report frame-time variation as
well as the average. Exclude transitions, captures, readbacks and timed-out
windows. Verify character movement and release with the enabled candidate.
Repeat gains before promotion, preserve a rollback, and record the exact tested
artifact. Until approximately 30 FPS is demonstrated under those conditions,
do not proceed to physical-console testing on the strength of these results.
