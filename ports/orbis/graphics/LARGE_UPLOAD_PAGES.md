# Larger transient upload pages

`/data/cordial-upload-pages-large` selects a 4 MiB minimum size for fresh
transient vertex/uniform upload pages in the profiled Orbis game. The default
remains 1 MiB. Removing the marker restores that minimum for subsequent pages;
already-recorded owners keep their immutable allocations until retirement.
Retained-page mode is unchanged.

The 256 MiB aggregate reservation ceiling is unchanged. If less than 4 MiB is
available, allocation falls back to the standard 1 MiB minimum. Larger requests
still use the existing size/alignment rules, and requests that cannot fit still
fail. This does not infer GPU completion from CPU recording or reuse pending
owner memory. The pinned donor driver is unchanged.

## Why repeat the experiment

The earlier 4 MiB candidate reduced CPU allocation/retirement cost but showed
no meaningful FPS gain. The subsequent [display lifecycle fix](DEFERRED_FLIP.md)
established that its deferred-flip flag could be stale after joining a game.
The present comparison therefore uses the corrected native mode throughout,
with the other accepted opt-ins held constant.

## Verification

All 104 host tests, Cargo release and full serial workspace tests pass. Native
Vulkan-validation run `run-oqsv5vmg` passes the full fixture, including 4 MiB
copy/direct upload rounds with immutable red/green pixels, default/retained
controls, fallback after 255 MiB reserved, rejection above the ceiling, complete
retirement, and display recreation. Guest pass, exit zero and runner/display
cleanup are verified.

The native fixture retains CPU snapshot-pool coverage while increasing the
upload rounds from six to eight. Timing assertions derive from the round count.
No Roblox assets, private session state or raw captures are committed. The
standalone Orbis probe has no Cordial MCP endpoint; the established private
file controls provide input/captures. This is emulator evidence, not physical
PS4 or package validation.

## Horse Trials controls (2026-11-08)

Run `run-bozr8re9` toggles 1/4/1/4 MiB in the same stableyard view. Each
45-second window follows a 15-second warmup with 10 Hz pointer input; first
partial rows are excluded. Native scaled fetch, GPU allocation recycling, CPU
snapshot pooling, typed packing, prefix suppression, frame pipeline, deferred
flips, owned texture transitions, 128 MiB texture caching, sampler variants and
uniform detail stay enabled. There are no builds or captures during accepted
windows.

| Minimum page | Frames | FPS | Creates/frame | Page retirement ms/frame | Uniform reserve ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 MiB A1 | 1110 | 25.134572 | 10.914 | 3.248037 | 1.001012 |
| 4 MiB B1 | 1140 | 26.024778 | 3.000 | 1.526136 | 0.716516 |
| 1 MiB A2 | 1110 | 24.835534 | 10.922 | 3.228387 | 1.059933 |
| 4 MiB B2 | 1140 | 26.446171 | 3.000 | 1.586504 | 0.673538 |

The paired FPS gains are +3.54% and +6.48%. Page retirement saves 1.722 and
1.642 ms/frame; uniform reservation saves 0.284 and 0.386 ms/frame. Uniform
copying remains 1.435–1.452 ms/frame, so this does not reproduce the substantial
copy regression from retaining upload pages across completed frames.

All accepted rows have effective deferred mode one and zero same-scope flip
waits. QueuePresent stays 0.0137–0.0141 ms/frame. Draw counts range from 435.0
to 438.3/frame; packed-GPU fallbacks are zero. Sampled upload reservations rise
from 10–11 MiB to 12 MiB (these samples are not a whole-process peak).

Rendering and a one-second W press with automatic release pass in captures
outside the measurement windows. The repeated gain justifies retaining this as
an opt-in; 1 MiB remains the default and rollback. The approximately 30 FPS
goal remains outstanding. Changed-view post-movement measurements are not a
substitute for that control scene.

The full 600-second game observation, guest finalisers/teardown, exit zero
and runner/display cleanup pass. All fourteen experiment markers are removed.

A complete post-movement detail window contains 1230 frames at 28.070 FPS.
This is a changed view, not a control/goal result. Pack costs 4.029 ms/frame
(execute 1.977, exact copy 1.524, float fallback 0.378, allocation 0.624,
bind 1.037). Page retirement is 1.486 ms, texture retirement 2.694 ms, uniforms
6.628 ms (reserve 0.204, copy 1.178), API buffer calls 4.788 ms and packed-cache
invalidation 1.243 ms. These nested scopes must not be added together.

ELF SHA-256:

- client: `389a40ec5c78b51db08539f114dd412223f489c2d9a2024306eb76f95ad4346b`
- fixture: `ca516caf325eed52a0a8f849a81f2bdb563de7792b07f0a714ad38d0717acd2a`
