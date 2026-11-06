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
`build/emulator-fd-build/shadps4-interval-visit`; the final instrumented one is
`build/emulator-fd-build/shadps4-videoout-stages`.

The runner's optional `--emulator-videoout-timing` enables bounded host records
(4096 per stage). `--emulator-present-mode Fifo` and `--emulator-vblank-hz 60`
set only the isolated profile. Defaults are unchanged when flags are absent.
VideoOut records split dispatch, PrepareFrame, ready-to-present queue waiting
and the presenter. Host presenter records split acquisition, UI, recording,
flush and the final present section. That last section includes acquisition
of Scheduler::submit_mutex plus vkQueuePresentKHR: it does **not** isolate WSI
from mutex contention. Logging itself adds overhead; these are observations,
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

Next discriminating experiment: split Scheduler::submit_mutex acquisition from
vkQueuePresentKHR in the isolated diagnostic emulator. Only then evaluate a
scoped fix for the measured cause. Do not remove guest fence/flip waits or
increase vblank to manufacture a frame-rate gain. The second emulator and
host display scheduling can affect these numbers; they do not predict PS4 FPS.
