# Width-selectable clean-buffer batching (2026-11-07)

`buffer-fault-wide-after-batch.patch` applies after the 16 KiB batching patch.
It preserves the clean-buffer eligibility, region lock, GPU-dirty-neighbour
refusal, exact readback path, exact texture invalidation and live-mapping
protection clipping. The optional width is restricted to 16 or 64 KiB; any other
value passed to the tracker uses the exact path. Both widths divide the 4 MiB
region size, and a request crossing its selected block boundary stays exact.

Batching remains disabled by default. When enabled, 16 KiB remains the selected
default; `CORDIAL_BUFFER_FAULT_BATCH_KIB=64` selects 64 KiB. For same-process
controls, `CORDIAL_BUFFER_FAULT_BATCH_WIDE_CONTROL=/absolute/marker` selects
64 KiB by presence and 16 KiB by absence. The existing enable marker remains
independent. PAGE_WATCH adds `batch_bytes` (zero while disabled).

The same log adds cumulative `buffer_upload_bytes` and `buffer_upload_ranges`.
These count successfully prepared UploadCopies in BufferCache::SynchronizeBuffer,
not all GPU transfers, image uploads or kernel memory traffic. They quantify
additional buffer upload work from false-positive CPU-dirty pages. Counters are
opt-in with page-watch timing; no additional clocks are added.

## Validation and artifact

The actual tracker/region/page component fixture passes independently for both
sizes. It checks exact/off behaviour, unsupported width fallback, near and far
GPU-dirty neighbours, precise/disabled readback settings, dirty-source callback
routing, block boundaries, larger requests, independent watchers and a readonly
file hole. Native Vulkan run-4f47kwam passes with 64 KiB enabled and reports
batch_bytes=65536. Final-binary native Vulkan run-mrbrq0tw also passes with
16 KiB enabled; both emulator exits are zero with complete display cleanup.
The patch reproduces four source files byte-for-byte against
saved pre-change files. Existing baseline and 16 KiB binaries remain preserved.

Candidate: build/emulator-fd-build/shadps4-buffer-fault-wide, SHA-256
`d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476`.
No proprietary code, session material, PKG change or physical PS4 result.
The standalone Orbis probe has no Cordial MCP endpoint; the existing private
file-control interface supplies input and captures.

## Same-process game comparison

Horse Trials run-ygku1mdg, isolated NVIDIA display, 1280x720, 60 Hz FIFO.
Seven 45-second windows each receive 450 pointer events (~10 Hz). Join/world
warmups are excluded. Texture cache 128, GPU packed cache and uniform detail
profiling remain constant. Standard means transient upload pages and batching
off; both retained cases reuse upload pages. No client binary changes.

Only complete, matching-policy guest windows without readback/errors are
accepted. Host counter endpoints must lie within each contiguous accepted
segment and agree on batch width; excluded gaps are never bridged. Partial
interleaved records are discarded. Host/guest sample counts therefore differ.
Timing phases overlap; handler time covers all tracked GPU mappings. Upload
MB is decimal and covers prepared buffer synchronization copies only.

| Mode | Guest/host frames | FPS | Uniform copy ms/frame | Writes/frame | Handler ms/frame | Buffer upload MB/frame |
|---|---:|---:|---:|---:|---:|---:|
| transient1 | 510/510 | 11.967 | 1.529 | 0.94 | 0.017 | 12.884 |
| small1 | 480/450 | 11.433 | 3.370 | 634.33 | 6.143 | 10.906 |
| wide1 | 480/390 | 12.060 | 1.406 | 160.22 | 2.674 | 10.880 |
| transient2 | 480/450 | 11.571 | 1.528 | 0.42 | 0.010 | 11.713 |
| small2 | 480/450 | 11.497 | 3.420 | 633.61 | 6.185 | 10.960 |
| wide2 | 510/480 | 12.000 | 1.446 | 162.08 | 2.784 | 11.007 |
| transient3 | 450/390 | 11.863 | 1.505 | 0.69 | 0.015 | 11.652 |

64 KiB improves FPS over adjacent 16 KiB controls by 5.48% and 4.38%.
Handled writes fall about 75%; uniform copying falls about 58%. Prepared
buffer uploads change -0.24% and +0.43%, with slightly different scene draws
(~428–432/frame). This is not evidence that wider batches never over-upload.

Standard controls span 11.571–11.967 FPS, while 64 KiB reaches 12.000–12.060.
The small difference from the fastest standard control does not establish a
robust net gain. Keep transient uploads as default, batching disabled, and
16 KiB as the enabled default. 64 KiB remains an explicit diagnostic option.
Other host workload was not stopped; these are emulator results, not PS4 FPS.

World capture confirms the intended scene. This run used a stationary view;
no fresh 64 KiB movement check was completed before its normal observation
timeout. Game exit is zero and guest process finalizers complete. Both host
control files and the four added game diagnostic/cache markers were removed.
The isolated game and native-64 display wrappers report complete cleanup.

Local evidence: build/fault-wide-{transient1,small1,wide1,transient2,small2,wide2,transient3}.json,
build/fault-wide-summary.json, build/analyse-fault-wide.py,
build/fault-wide-test.log, and build/frame-split-fault-wide-world.png.
Next investigate the remaining command/GL CPU cost under standard transient
uploads; avoid escalating batch width without another discriminating test.
