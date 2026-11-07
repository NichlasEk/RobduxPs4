# Page-watch timing diagnostic (2026-11-07)

The opt-in verifier patch `page-watch-timing-after-videoout.patch` adds counters
for the Linux signal-based page-watch backend. It applies after the existing
mapped-range, interval-visit and VideoOut timing patches in the local verifier
checkout. It does not change watcher counts, invalidation, live-range clipping,
GPU writeback, permissions, locks or allocation policy. The userfaultfd backend
is not covered by this diagnostic.

Enable only in a diagnostic process with `CORDIAL_PAGE_WATCH_TIMING=1`.
The default is off. Configuration happens before registering the fault handler.
Signal-handler scopes use CLOCK_MONOTONIC and compile-time-verified lock-free
atomic counters; they do not log, allocate or take new locks. VideoOut prints
cumulative counters every 30 flips, without addresses or memory contents.
The off path performs no clock reads or counter updates.

- `write`/`read`: calls and inclusive wall time inside PageManager's registered
  access-violation handler, plus separately counted handled results.
- `protect`: live-mapping intersection traversal, lock acquisition and protection.
- `permission`: AddressSpace::Protect calls within those live intersections,
  plus requested bytes. This includes the host protection operation; it is not
  an isolated kernel-only syscall timer.

Counters are not a coherent cross-thread snapshot. Long-window endpoint
differences amortise boundary effects. Protection scopes overlap fault handlers
and other threads; their times must not be added. Handler timing excludes kernel
fault entry, earlier signal dispatch and instruction retry, and covers all GPU
mappings rather than only uniform uploads. Instrumentation has overhead: these
runs attribute work, not the uninstrumented emulator's exact latency.

## Reproduction and guards

Preserved baseline: `build/emulator-fd-build/shadps4-videoout-split`, SHA-256
`7cd8aa888238515f9adbdf3cff0b6f274a6a36da05a866116f530a050c707ccc`.
Instrumented candidate: `build/emulator-fd-build/shadps4-page-watch-timing`, SHA-256
`82a6eb7db4ce5d8e8abba4d3b11c3a6335cb3743db101f3629b61473d3b65125`.
The patch reproduces all three modified/new source files byte-for-byte against
saved pre-change files. Existing unrelated verifier patches are preserved.

```
c++ -std=c++20 -O2 -Ibuild/emulator-fd-source/src \
  ports/orbis/emulator/page-watch-timing-test.cpp -o build/page-watch-timing-test
build/page-watch-timing-test
python3 ports/orbis/emulator/page-watch-test/run.py \
  build/emulator-fd-source build/page-watch-timing-hole-final
CORDIAL_PAGE_WATCH_TIMING=1 build/page-watch-timing-hole-final
```

The helper test checks disabled/enabled counters inside a real SIGUSR1 handler,
1,000 handled signals, nested scopes, reporting and re-disabling. The actual
PageManager component passes nested watcher removal with a readonly file hole,
both with timing off and on. Native Vulkan validation run-ooyn_mrl passes the
full graphics fixture, including retired-address readonly remapping.

The Orbis probe has no Cordial MCP endpoint, so the existing private file-control
interface provides input and captures. No proprietary code or session material
is committed. No new PKG or physical PS4 result is implied.

## First controlled game run

Run-mbnjda1l uses the isolated GPU display, FIFO/60 Hz, UNORM8, 128 MiB texture
cache and packed GPU cache. Typed packing and texture lookup hints stay off.
Uniform detail and host page-watch timing stay on in every accepted window.
Join/world warmups are excluded. Each completed phase has 450 pointer events
at 10 Hz over 45 seconds; no builds or requested captures overlap those phases.

Only complete, uninterrupted PAGE_WATCH records are parsed. Some startup records
are interleaved with the emulator's logger and are discarded. Guest windows
exclude partial, wrong-policy, readback and present/fence-error records. Host
counter pairs must fit entirely inside a contiguous accepted guest interval;
no pair may bridge an excluded readback window. The observed flip argument
relation `arg = 2 * end_frame - 2` is checked against every accepted guest row.
Host counters therefore sometimes cover fewer frames than guest FPS.

| Policy | Guest frames | FPS | Host frames | Handled writes/frame | Write-handler ms/frame | Protect ms/frame | Permission ms/frame | Uniform copy ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Transient 1 | 510 | 12.171 | 480 | 1.033 | 0.020 | 1.705 | 1.650 | 1.507 |
| Retained 1 | 390 | 10.103 | 330 | 2127.021 | 13.255 | 12.065 | 11.434 | 7.314 |
| Transient 2 | 510 | 12.028 | 480 | 0.635 | 0.012 | 1.726 | 1.672 | 1.503 |

All counted write calls are handled; accepted host intervals have zero read
fault-handler calls. Protection requests rise from ~42 to ~2,156/frame with
retention, while requested protected bytes remain broadly similar (~27-29 MB
per frame). Handler time covers all tracked GPU mappings, not only the uniform
copy timer. The counters locate a repeated small-range protection/fault burden,
not a slow memcpy algorithm by itself. They do not justify removing protection.

The 480-second observation ends normally during retained 2; its input loop times
out and no partial retained-2 result is accepted. This run has one retained
window bracketed by two controls, not two completed pairs. A fresh repeat is
required. Raw completed windows: build/page-watch-{transient1,retain1,transient2,summary}.json.
First-run teardown/finalizers complete, emulator and display exit 0 with cleanup.
No fresh post-measurement movement check completed before that time limit.

## Independent repeat

Run-i2jj713t repeats four completed 45-second/450-event phases with the same
policies and exclusion rules. The total observation allows 600 seconds. Both
pairs show the same write-watch increase, rather than relying on the incomplete
first run. Absolute FPS across different servers/runs is not a controlled pair.

| Policy | Guest frames | FPS | Host frames | Handled writes/frame | Write-handler ms/frame | Protect ms/frame | Permission ms/frame | Uniform copy ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Transient 1 | 480 | 11.645 | 450 | 0.182 | 0.003 | 1.726 | 1.671 | 1.566 |
| Retained 1 | 360 | 9.121 | 330 | 2421.815 | 15.277 | 13.683 | 12.931 | 7.940 |
| Transient 2 | 450 | 11.203 | 420 | 0 | 0 | 1.808 | 1.749 | 1.602 |
| Retained 2 | 330 | 9.154 | 270 | 2405.085 | 15.385 | 13.830 | 13.070 | 8.029 |

Protection calls increase from ~45-49 to ~2,440-2,456/frame; every counted write
fault is handled and accepted intervals again have zero read-handler calls.
Inspection of this Linux AddressSpace::Impl::Protect confirms the permission
scope wraps a single mprotect call plus flag preparation/error checking. It
measures elapsed time around that call, not isolated kernel CPU time.

The regression is now localised: retaining the pages creates thousands of
handled write-watch faults and small protection calls. Inclusive handler time
is ~15.3 ms/frame, with protection accounting for substantial overlapping work.
This is not evidence that all 15.3 ms belongs to uniform copying, nor that one
can recover it in the already-faster transient mode. No new FPS improvement or
production policy change is claimed. The current transient default is retained.

INFERRED next-change constraint: blindly widening Rasterizer::InvalidateMemory
would also widen TextureCache invalidation, which marks overlapping images
CpuDirty. A buffer-specific batching experiment needs separate texture handling,
GPU-modified readback and readonly-hole guards; it cannot simply remove memory
protection or treat unwritten neighbouring images as CPU-modified.

Movement and automatic W release are verified after restoring transient policy.
All private cache/diagnostic markers are removed. Raw repeat windows:
build/page-watch-repeat-{transient1,retain1,transient2,retain2,summary}.json.
Local analysis scripts: build/analyse-page-watch.py and
build/analyse-page-watch-repeat.py; raw host counters are in each run's
client_probe/emulator.log. No physical PS4 result or package change.

Default-off native Vulkan validation run-gghj4f9g also passes; its emulator log
contains zero PAGE_WATCH records. The helper builds with -Wall -Wextra -Werror.

All four emulator/display runs exit 0 with cleanup complete. Both game sessions
complete activity teardown and guest finalizers. No test sessions remain running.

## Guarded batching follow-up

[Clean-buffer batching](BUFFER_FAULT_BATCH.md) reduces retained-mode write faults
by about 75% and improves that mode by 14.5-16.2% FPS in repeated controls.
The existing transient policy remains faster and stays the default.
