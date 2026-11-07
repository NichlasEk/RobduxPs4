# Opt-in clean-buffer fault batching (2026-11-07)

`buffer-fault-batch-after-timing.patch` applies after the page-watch timing patch.
It preserves the original exact texture invalidation. Only BufferCache supplies
the new optional flag to MemoryTracker::InvalidateRegion; it defaults to false.

For a nonempty request of at most eight bytes wholly inside one aligned 16 KiB
block, the existing region lock covers both the GPU-dirty check and the CPU-state
change. A batch is allowed only if that entire block has no pending buffer GPU
writes, even when GPU readbacks are disabled. Any dirty neighbour prevents the
expansion. A dirty source retains the original readback callback and exact
range. Other requests retain the old path. The batch never crosses a 4 MiB
RegionManager boundary. CPU-dirty false positives may cause extra uploads;
they are not skipped without measurement.

PageManager still changes individual watcher counts and clips host protection
to live GPU mappings. Texture watchers remain independent. No texture dirty
range is widened, no lock is dropped and no memory protection is disabled.

The Linux diagnostic control is `CORDIAL_BUFFER_FAULT_BATCH=1`, default off.
Alternatively `CORDIAL_BUFFER_FAULT_BATCH_CONTROL=/absolute/marker/path` selects
by marker presence, polled at VideoOut boundaries for same-process controls.
That setting is local to the diagnostic process; it is not an emulator UI or
Cordial package default. PAGE_WATCH reports the selected policy as `batch`.

## Tests and artifacts

The [component test](fault-batch-test/README.md) uses actual tracker/region/page
code and real mprotect, with documented dependency adapters. It passes GPU-dirty
neighbour, exact readback, boundary, independent watcher and readonly-hole guards.
Native Vulkan validation run-dq6d2em9 passes with batching and timing enabled,
including queued pixel and retired-GPU-address readonly remapping checks.
The patch reproduces all five files against saved pre-change source files.

Candidate: build/emulator-fd-build/shadps4-buffer-fault-batch, SHA-256
`5e84f957dde54f9cbe2117c5299acbe1e474c8b4c145c0aa8737eccfe93db226`.
Prior diagnostic and baseline emulator binaries remain preserved. No proprietary
client code, session material, new PKG or physical PS4 evidence is included.
The Orbis probe lacks Cordial MCP; its existing private input interface is used.

## Same-process game comparison

Horse Trials run-naq4l9h0: isolated GPU display, FIFO/60 Hz, UNORM8, 128 MiB
texture cache and GPU packed cache enabled; typed packing and lookup hints off.
Host page-watch timing and guest uniform detail stay enabled throughout. After
excluded join/world warmups, six 45-second phases each supply 450 pointer events
at 10 Hz. No builds or requested captures overlap accepted windows.

| Policy | Guest frames | FPS | Host frames | Handled writes/frame | Handler ms/frame | Uniform copy ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Transient, batch off 1 | 450 | 10.596 | 420 | 0.229 | 0.005 | 1.576 |
| Retained, batch off 1 | 360 | 8.889 | 300 | 2385.980 | 15.352 | 8.171 |
| Retained, batch on 1 | 390 | 10.326 | 330 | 611.885 | 6.330 | 3.256 |
| Retained, batch off 2 | 390 | 8.931 | 360 | 2426.142 | 15.501 | 8.266 |
| Retained, batch on 2 | 420 | 10.227 | 390 | 604.126 | 6.116 | 3.129 |
| Transient, batch off 2 | 450 | 11.007 | 420 | 0 | 0 | 1.555 |

Batching improves retained-mode FPS by 16.17%/14.51% and cuts handled write
faults by 74.35%/75.10%. Uniform-copy cost falls by 4.915/5.137 ms/frame. Host
handler time covers all tracked mappings, not only uniform copies. Nested host
protection times must not be added to handler time. Accepted host intervals have
zero read-handler calls.

The current transient default is still faster than retained batching. This is
an improvement to the experimental retained path, not an improvement over the
shipping policy. Keep both page retention and buffer batching opt-in. Changing
the Cordial default would also affect unpatched emulators and physical PS4,
which these measurements do not validate.

Guest analysis excludes first partial, wrong-policy, readback and present/fence
error records. Host endpoints must fit within contiguous accepted guest intervals
and have matching batch policy, checked using the observed flip/frame relation.
Interleaved incomplete host log records are excluded. Thus host and guest sample
sizes differ; no counter difference bridges an excluded readback interval.

Fresh world/UI capture and W movement with batching plus retention enabled are
verified after all accepted phases; automatic key release is acknowledged.
All diagnostic/cache markers, including the separate host batch marker, are
removed afterwards. Raw windows: build/fault-batch-{transient1,off1,on1,off2,on2,transient2,summary}.json.
Analysis: build/analyse-fault-batch.py. Guest/host logs remain local under the run.

Next candidate: assess a larger clean-buffer batch with the same GPU-dirty and
readonly-hole guards. More false-positive CPU dirtiness can increase upload
traffic, so fewer faults alone would not establish an improvement.

Default-off native Vulkan run-jdejubh2 also passes and reports only batch=0.
All three emulator/display runs exit 0 with cleanup complete; the game completes
activity teardown and guest finalizers. No owned test sessions remain running.
