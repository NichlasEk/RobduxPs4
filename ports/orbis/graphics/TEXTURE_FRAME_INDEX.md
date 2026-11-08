# Frame texture lookup index

The earlier optional single-slot hints accelerate hits but still scan every
sampler in every snapshot on a miss. A measured default-dispatch-cache sample
spent 6.172 ms/frame in frame texture lookup. This is nested in draw/uniform
work, not additive to those parent times.

The new index groups sampler-bearing records by source name. It retains only
one-based indices and links stored in snapshot metadata, so growing/relocating
the snapshot array does not invalidate references. Chains preserve original
scan order. Every hit still validates name, revision, render target and all
sampler parameters; deleted sources remain misses. Persistent cache owners
retain priority and their use epochs are updated as before.

Only records preceding the current upload are indexed. Earlier records are
immutable until retirement; the current record is searched directly because
its sampler slots can still be filled after an earlier lookup miss. Each old
record is visited once when it becomes eligible. Failed current uploads can
remove their record without leaving indexed references into it. Retirement
clears the index before destroying snapshots, even when the next frame reuses
the same address and count. Indices do not own GPU resources or alter lifetime.

The final default is enabled. With frame profiling,
/data/cordial-texture-frame-index-disable restores the original scan; removing
it restores indexing at a frame boundary. The initial candidate used an enable
marker with default off. FRAME_TIMING
reports texture_frame_index and cumulative texture_frame_index_build_probes.
texture_frame_probes counts query comparisons; construction work is separately
counted, and its time remains inside texture_frame_lookup. Existing persistent
and single-slot hint policies are independent and held fixed during comparison.

Host scan-oracle tests compare exact owner pointers across colliding names,
complete key mutations, deleted sources, growing current records, array
relocation, upload rollback, persistent priority, retirement and same-address/
same-count reuse. At maximum snapshot count, a repeated empty miss checks only
the current sampler record, without revisiting the indexed empty records.
All 92 host tests pass. The new test also passes ASan/UBSan with leak checking.

Native integer_vertex_probe run-akgf9i7_ passes with Vulkan validation: texture
pressure/pixel cases run off/on, then the index remains enabled for the rest
of the graphics fixture. Gameplay measurement is separate from this evidence.

Candidate ELF SHA256:
- client_probe: b9e11fe94a5f01e8d64b42e10bea7d0fe4d3438409f02e4ac3effd592039cef2
- integer_vertex_probe: 20a75a49d1f83780e8cda877b1f2c7898b0b6c8954e92537e09f1f4d82e314ce

Only client_probe and integer_vertex_probe Orbis targets were built. The
standalone Orbis probe has no Cordial MCP endpoint; existing private file
control is used for game input/captures, without compositor input. No Roblox
implementation changes, proprietary files, new PKG or physical PS4 evidence.

## First repeated game series (128 MiB textures)

Horse Trials run-rhcm65ep, same process, FIFO/60 Hz and 1280x720. Dispatch cache
and GPU packed cache on, uniform detail on, transient uploads, async sync off,
legacy lookup hints off. Four complete 45-second/450-event periods. The first
transitional record is excluded; readback/error windows are excluded; exact API
time/count partition sums checked. World and enabled movement/key release are
verified outside measurements. The slow-connection warning appears in both
movement captures; no network fix is claimed.

| Period | Frames | FPS | 30-frame FPS range | Draws/frame | Frame lookup ms | Query probes/frame | Index build probes/frame |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| off1 | 540 | 12.621 | 11.616–13.639 | 424.35 | 0.608 | 236593 | 0 |
| on1 | 510 | 12.655 | 11.998–13.954 | 424.20 | 0.134 | 1560 | 11882 |
| off2 | 480 | 12.413 | 11.611–13.739 | 425.30 | 0.617 | 237974 | 0 |
| on2 | 540 | 12.965 | 12.157–14.517 | 424.02 | 0.128 | 1559 | 11879 |

The old lookup costs only ~0.61 ms here, unlike the earlier 6.17 ms sample in
another process/position. The index reduces that to ~0.13 ms including building
its buckets, but FPS pairs are +0.26% and +4.44%. This establishes a component
saving, not a robust game-wide gain or reproduction of the earlier heavy cost.

## Same-process repeat at 64 MiB

After the first movement check, keep the new camera position fixed, restore
the normal 64 MiB texture budget, and warm with 15 seconds of 10 Hz input.
Four complete 25-second/250-event off/on/off/on periods follow. GPU packed cache
remains enabled; other policies remain as above. Do not compare FPS directly
between the 128 and 64 MiB series: the camera changed between them.

| Period | Frames | FPS | Draws/frame | Frame lookup ms | Query probes/frame | Index build probes/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| off1 | 150 | 8.057 | 396.17 | 4.022 | 1365597 | 0 |
| on1 | 150 | 8.396 | 391.77 | 0.134 | 1690 | 12226 |
| off2 | 150 | 8.257 | 391.55 | 3.898 | 1352900 | 0 |
| on2 | 180 | 8.593 | 391.96 | 0.133 | 1694 | 12245 |

Paired FPS changes are +4.20% and +4.07%; frame lookup falls from 4.02/3.90 ms
to 0.134/0.133 ms, including index construction. Index query comparisons fall
from ~1.35 million to ~1,690/frame plus ~12,240 construction probes. Uniform
work is still ~45 ms with indexing enabled in this pressure case, so index
work does not resolve the much larger repeated-upload cost at the smaller
budget. Another enabled movement/key-release check passes at 64 MiB.

## Final default-on artifact

The final source enables the index in ps4glInit and exposes the disable marker
described above. All 92 host tests pass again. Native Vulkan run-zfdztd9l passes
the pressure/pixel controls and the remaining graphics fixture; emulator and
isolated display exit/cleanup are normal. Initial game run-rhcm65ep completes
observation, activity teardown and guest finalizers with emulator exit zero.

Final ELF SHA256:
- build/orbis-loader-opt/linker/client_probe.elf:
  e9876d7484ba91cf9581ffd803e4bda6937f4a9f0a9563d3ab6162dde2cb0094
- build/orbis-loader-opt/graphics/integer_vertex_probe.elf:
  0012834bb7e0978845c1d4d562184248e04c98829a71daf53b1f7e3615cc42fd
- Emulator build/emulator-fd-build/shadps4-buffer-fault-wide:
  d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476

## Final default-on game run

Run-8hexxi21 completes both series with the final artifact. Startup world records
show index=1 and dispatch_cache=1 without enable markers. Controls use the new
disable marker. Same timing/input validation as above; captured world movement
and automatic key release pass after both budgets. The 64 MiB series starts
after the first movement and a new warm-up, so compare within each series.

### 128 MiB, four 45-second periods

| Period | Frames | FPS | 30-frame FPS range | Draws/frame | Frame lookup ms | Query probes/frame | Build probes/frame |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| off1 | 510 | 12.089 | 11.759–12.854 | 433.43 | 7.252 | 2573017 | 0 |
| on1 | 510 | 12.337 | 9.942–15.002 | 433.11 | 0.139 | 1636 | 12319 |
| off2 | 360 | 9.503 | 7.427–12.081 | 433.84 | 8.473 | 2805335 | 0 |
| on2 | 570 | 13.406 | 12.158–15.006 | 432.97 | 0.129 | 1636 | 12319 |

### 64 MiB, four 25-second periods

| Period | Frames | FPS | 30-frame FPS range | Draws/frame | Frame lookup ms | Query probes/frame | Build probes/frame |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| off1 | 120 | 7.100 | 6.896–7.408 | 405.51 | 10.472 | 3741711 | 0 |
| on1 | 150 | 7.706 | 7.530–8.334 | 405.33 | 0.130 | 1785 | 11541 |
| off2 | 120 | 7.157 | 6.845–7.468 | 405.18 | 10.415 | 3737981 | 0 |
| on2 | 150 | 7.531 | 7.347–7.790 | 405.23 | 0.132 | 1787 | 11552 |

At 128 MiB, lookup is reduced from 7.25/8.47 to 0.139/0.129 ms/frame. Other
work also slows substantially in off2, so the raw +41.07% second pair must not
be attributed entirely to indexing; the first pair is +2.05%. At 64 MiB, pairs
are +8.53%/+5.21% with nearly identical draw counts and lookup 10.47/10.41 ->
0.130/0.132 ms/frame. This supports default-on indexing with a rollback, but
not a fixed game-wide percentage across changing content and host contention.

The established 128 MiB/GPU-cache test configuration reaches 12.34/13.41 FPS
in its enabled final periods. These optional cache settings are still separate
from the default-on index and dispatch cache. The 30 FPS target remains unmet;
all cache/presentation settings must accompany any eventual acceptance claim.

Both game observations complete normal activity teardown and guest finalizers,
with emulator exit zero and isolated-display cleanup. All added cache/profile
markers are removed. No emulator/display from these test runs remains active.
