# CPU submission and presentation boundaries (2026-11-06)

This is diagnostic instrumentation, not a synchronization optimization. Original
queue submissions, fences, flip calls, event waits and return values remain.
The production presentation/cache defaults are unchanged. No new PKG or
physical PS4 result is claimed.

Profiling adds a fence-status observation before the existing fence wait and
thread-local link wrappers around our native driver's SubmitFlip/WaitEqueue
calls. Observation is scoped to QueuePresent on the calling thread. A matching
flip argument, buffer index and bounded completion timestamp are required;
errors are counted rather than interpreted as valid timings. Disabled timing
keeps the existing profiling counters unchanged. CPU fence wait is not hardware
GPU execution time. shad's GetGpuClock64 uses the host clock, so guest GPU
queries do not independently establish physical GPU time.

The separately applied `../emulator-videoout-timing.patch` instruments the local
shad source, preserving its GPL-2.0-or-later license. It is not linked into
Cordial. Base file and executable SHA256 values are in the adjacent JSON
manifest. The patch is incremental over the existing local patched emulator;
it does not recreate that entire source tree. Verify those base file hashes,
then apply with `git apply --check` and `git apply` in that source checkout.
Rebuild its existing shadps4 target. The preserved baseline executable is
`build/emulator-fd-build/shadps4-interval-visit`; the initial instrumented one is
`build/emulator-fd-build/shadps4-videoout-stages`. The follow-up split is
`build/emulator-fd-build/shadps4-videoout-split`; the manifest records both hashes.

The runner's optional `--emulator-videoout-timing` enables bounded host records
(4096 per stage). `--emulator-present-mode Fifo` and `--emulator-vblank-hz 60`
set only the isolated profile. Defaults are unchanged when flags are absent.
VideoOut records split dispatch, PrepareFrame, ready-to-present queue waiting
and the presenter. Host presenter records split acquisition, UI, recording,
flush and the final present section. The original last section includes acquisition
of Scheduler::submit_mutex plus vkQueuePresentKHR. The follow-up additionally
reports `lock_wait_us`, `swapchain_present_us`, `wsi_us`, `recreate_us` and
`unlock_us`. `wsi_us` directly brackets the Vulkan present call; it is nested
inside `swapchain_present_us`. The other four fields sum to the original
`present_us`. Original locking, queue calls and error handling remain intact. Logging itself adds overhead; these are observations,
not an FPS comparison against an uninstrumented control.

Native Vulkan-validation runs pass all graphics/pixel/cache tests and the new
30-frame minimal-triangle fixture. FIFO/60 Hz run-oway79vc averages 31.455 ms
presentation and 1.078 ms fence wait with zero flip-correlation errors.
Immediate/60 Hz run-pku34jmt still waits about 33.8 ms in its single-triangle
sample. Immediate/120 Hz run-emuk1rfc averages 25.510 ms over 30 frames. The
latter changes synthetic guest pacing and is not a Roblox optimization or a
physical-console result. Mailbox falls back to FIFO on this isolated display.

All 88 host tests, Rust release build and 1,885 serial Rust tests pass
(38 ignored). Logs: build/present-trace-{final-host-tests,rust-build,rust-tests}.log.
The standalone Orbis probe exposes no Cordial MCP endpoint, so the existing
private file-control harness provides input and captures. Proprietary data
and session contents remain local and are not included in this change.

## Correlated game measurements

Run-c_99rpz_, final instrumented emulator, FIFO/60 Hz, two 45-second windows
with 450 pointer events each (10 Hz). Both optional caches enabled; texture
lookup hints disabled; retained map staging and unrelated-invalidation skipping
enabled. The world was loaded before measurement; first partial records and
readback-containing records are excluded (one record in window 1). No builds
or requested captures overlap the measurement windows. These are repeat
observations of one configuration, not an A/B optimization comparison.

| Metric | Window 1 | Window 2 |
| --- | ---: | ---: |
| Accepted frames | 300 | 330 |
| Presentations/s | 8.104 | 8.084 |
| Draws/frame | 429.84 | 429.75 |
| Guest queue submit, ms/frame | 0.139 | 0.140 |
| Guest fence wait, ms/frame | 16.779 | 16.322 |
| Guest QueuePresent, ms/frame | 33.453 | 33.524 |
| SubmitFlip call, ms/frame | 0.0068 | 0.0067 |
| Flip completion to guest wakeup, ms/frame | 0.0369 | 0.0375 |
| Host dispatch, ms/frame | 0.031 | 0.030 |
| Host PrepareFrame, ms/frame | 0.071 | 0.070 |
| Host ready-to-present wait, ms/frame | 8.457 | 8.288 |
| Host full presenter, ms/frame | 24.799 | 25.043 |
| Host lock plus Vulkan-present section, ms/frame | 24.569 | 24.813 |

Host acquire/UI/record/flush combined are about 0.20 ms/frame. All accepted
flips match host records by argument; this donor increments twice per frame,
so observed arguments advance by two. The host total and guest completion
boundary agree to about 0.003 ms/frame. Matching intervals show one pending
fence and zero already-ready fences per frame; trace/status errors are zero.
Counter differences use adjacent original records, so excluded readback rows
do not inflate the rate. Guest GL time is about 76.8 ms/frame, including nested
phases; do not add overlapping timing categories to estimate a frame budget.

Raw evidence: build/present-trace-world{1,2}.json,
build/present-trace-summary.json and the run's client_probe/emulator.log.
Local correlator: build/analyse-present-trace.py. Measured guest artifact:
build/present-trace-client.elf. Fresh before/after W captures confirm movement
and automatic release is acknowledged. Activity teardown/finalizers complete,
emulator exits 0 and cleanup_complete is true. Temporary cache markers are
removed; the unrelated running emulator is untouched.

This initial experiment left submit-mutex contention and the Vulkan present
call combined. The follow-up below separates them. The second emulator and
host display scheduling can affect these numbers; they do not predict PS4 FPS.

## Submit-mutex versus Vulkan present follow-up

The split patch builds successfully and passes native run-9a1jdq2v with Vulkan
validation and all graphics/pixel/cache fixtures. Its 30 minimal frames average
31.760 ms presentation and 1.015 ms fence wait, with zero trace errors. All
88 host tests, Rust release and 1,885 serial Rust tests pass (38 ignored);
logs are build/videoout-split-{build,native,host-tests,rust-build,rust-tests}.log.
The guest executable is unchanged from the previous experiment.

Initial game run-uf0cuu3i supplies one complete 45-second/450-event window:
270 accepted frames, 6.641 presentations/s, 427.86 draws/frame, 49.142 ms guest
QueuePresent, 8.148 ms host ready wait and 40.568 ms inside the Vulkan call.
Submit-mutex acquisition averages 0.296 microseconds, maximum 1 microsecond.
The 360-second observation ends during the second window; that incomplete
window and the failed post-window capture are not used. The harness reports
diagnostic pass with cleanup and host exit -15 after observing completion.
The guest log confirms Activity teardown and guest process finalizers; host
exit -15 is the runner closing the emulator after that observation. Cache markers are removed. The pre-window capture also shows the game's
slow-connection warning. Absolute FPS differences against the earlier run are
not attributed to instrumentation or any optimisation.

Host diagnostic output can be interrupted by colourised emulator logger lines.
The local correlator build/analyse-videoout-split.py removes only complete
ANSI-coloured log records before parsing, rejoining the split diagnostic text.
It requires every accepted guest flip to have a matching host record, checks
that the four outer subphases sum exactly to present_us, and checks that wsi_us
fits inside swapchain_present_us. A missing field/correlation fails analysis;
no missing timing is replaced with zero. Guest readback-containing and partial
intervals are excluded as before. Raw metadata stays under build/.

Repeat run-ig8xf27_ uses the same binary and configuration, with a 600-second
observation budget. After loading the world and warming both optional caches,
two complete 45-second windows each deliver 450 pointer events (10 Hz).
No builds or requested captures overlap the windows. All 540 accepted flips
match host records and satisfy the timing-partition assertions; trace and
fence-status errors are zero. No readback-containing record is accepted.

| Metric | Repeat window 1 | Repeat window 2 |
| --- | ---: | ---: |
| Accepted frames | 270 | 270 |
| Presentations/s | 6.681 | 6.559 |
| Draws/frame | 437.14 | 431.84 |
| Guest QueuePresent, ms/frame | 47.900 | 48.067 |
| Host ready-to-present wait, ms/frame | 8.530 | 8.487 |
| Vulkan present call, ms/frame | 38.941 | 39.141 |
| Submit-mutex wait, microseconds/frame | 0.274 | 0.241 |
| Maximum submit-mutex wait, microseconds | 1 | 1 |
| Vulkan present call p95, ms | 47.670 | 48.168 |

Fresh captures confirm the world/avatar/UI and W movement; automatic key
release is acknowledged. A slow-connection warning is visible after the
windows. Cache markers are removed. Results are local at
build/videoout-repeat-world{1,2}.json and build/videoout-split-summary.json.

The lock is not a material contributor in these observed frames. Time is
inside the host Vulkan present call, which can include driver/GPU/presentation
waiting; this does not prove Xvfb alone causes it. These repeated observations
are not an A/B optimisation experiment, and the FPS difference from the prior
8.1 FPS run has not been causally attributed. No waits, production defaults,
game code or PKG changed, and no physical PS4 result is implied.

The follow-up [GPU display comparison](GPU_DISPLAY.md) keeps guest pacing and
cache policies fixed and measures both display routes with actual rendered
frames and input. It raises observed shad presentation rate from 8.27 to 12.10/s
and reduces the host Vulkan call from 24.38 to 0.19 ms. This is a host measurement
environment improvement; do not subtract the time to predict physical PS4 FPS.

The repeat run completes its 600-second observation, Activity teardown and
guest finalizers. The harness observes completion and reports diagnostic pass;
its normal cleanup terminates the remaining emulator with host exit -15 and
cleanup_complete=true. No diagnostic emulator remains; the unrelated emulator
is untouched. This host exit is distinct from guest finalization success.
