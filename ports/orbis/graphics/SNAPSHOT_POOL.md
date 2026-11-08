# Completed CPU snapshot metadata pool

> Lifecycle correction: the deferred-flip marker and cached profile flag did
> not prove the native swapchain mode after a game join. A later audit found
> synchronous submit/wait counters in these runs despite that flag. The measured
> CPU/FPS controls remain recorded results, but they do not establish behaviour
> with effective deferred flips throughout. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md)
> for the recreated-display fix and repeated controls.

The profiled Orbis marker `/data/cordial-snapshot-pool` enables a bounded pool
for completed CPU snapshot-record arrays. Default remains off. Removing the
marker frees idle arrays immediately; active arrays still retire through their
existing owner. GPU upload-page allocation, fences, images and budgets do not
change.

Retirement first releases query/target/cache pins and descriptor/texture owners,
then clears each used record. Only that completed array enters the context pool.
Reservation removes an idle pointer from the pool before transferring it to the
active recording. Existing detach/restore ownership stays unchanged; no array
is simultaneously pooled and recording-owned. Two idle slots, each at most
1,024 records, cap idle payload at 3,227,648 bytes on this ABI (1,576 bytes per
record); allocator headers/page rounding add a bounded amount. Oversized arrays
and arrays retired into a full pool are freed. Growth still uses the original
bounded allocation path. Disable and program/context teardown clear idle slots.

## Verification

103 host tests pass. The actual Vulkan retirement test additionally checks
active-owner isolation, cleared descriptors, reuse without aliasing, oversized
array rejection, two-slot saturation, disable and cleanup; ASan/UBSan pass.
Native Vulkan-validation run-9u7nlyc1 passes copy/direct uniform pixel checks,
repeated reuse, scheduled two-owner red/blue pixels and readback, and reset with
a queued image followed by an empty pool. Guest pass, emulator exit zero and
runner/display cleanup are verified.

Cargo release passes. The initial parallel workspace test hung in
`a_cloned_writer_pushes_into_the_same_process_from_a_different_thread` while
waiting for a plugin request. Its owned test process was inspected and stopped;
the full workspace suite then passed with `-- --test-threads=1`. No plugin code
was changed and the first run is not counted as a passing test.

## Horse Trials controls

Run-7djakzrv: four 45-second windows after 15-second warmups, 10 Hz input, first
partial rows excluded. Pipeline, deferred flips, asynchronous fences, owned
texture barriers, packed GPU cache, 128 MiB texture cache, sampler variants and
uniform detail stay enabled. No builds or captures occur in accepted windows.

| Pool | Frames | FPS | New record arrays/frame | Reuses/frame | Draw ms/frame | Record retirement ms/frame | Queue present ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| off A1 | 870 | 19.735 | 5 | 0 | 25.495 | 0.2931 | 9.244 |
| on B1 | 840 | 19.795 | 0 | 1 | 23.035 | 0.0004 | 11.892 |
| off A2 | 840 | 19.641 | 5 | 0 | 26.093 | 0.2791 | 8.462 |
| on B2 | 840 | 19.897 | 0 | 1 | 22.560 | 0.0004 | 11.936 |

Combined rates are 19.689 off and 19.846 on. This is a small overall difference,
not a meaningful step to 30 FPS by itself. Draw time and allocation removal
repeat, but QueuePresent wait absorbs most of the difference. Do not sum nested
phase timings or infer pure CPU time from wall-clock scopes. Unlike the rejected
larger-GPU-page candidate, this changes CPU metadata only; retain it opt-in for
controlled combination with a larger vertex-preparation change. It must still
prove an overall benefit in that combined comparison before default promotion.

Draw counts stay about 435/frame. Both on phases use one async fence/frame,
zero pending guards and no texture-budget rejects. Idle pool payload peaks at
1,613,824 bytes; upload pages remain about ten per frame. Rendering and W
movement with automatic release pass. All eight policy markers are removed.
Full 600-second observation and teardown complete: guest pass, emulator exit
zero, runner cleanup and isolated-display exit-zero/cleanup verified.
Session-to-session FPS is variable; earlier 22–23 FPS is not a guaranteed floor.
No physical-console test or package delivery is implied. The 30 FPS gate remains
unmet.

Local evidence: `build/snapshot-pool-*-measure.json`, `build/snapshot-pool-series.log`,
`build/frame-split-snapshot-pool-before.png`, `build/frame-split-snapshot-pool-after.png`.
The standalone Orbis probe has no MCP endpoint; established private file controls
supply input and capture. Raw game inputs and evidence stay local.

Tested ELF SHA-256:
- client: `b2548bf73192f0a1de211cb8f671d7ce258e328d3eba635548ebef3c1a051a44`
- fixture: `0aeec9c27afda236ae36983ecc5ed5d4593bdad7f4bf4b4edcd0037ed800fde9`

## Next larger change

Current pipeline input descriptions always use packed 32-bit attributes and
`p->vertex_stride`. Investigate immutable snapshots of original vertex formats
and native fetch conversion, preserving source validation, vertex IDs, missing
components, constants, divisors, cache keys and in-flight ownership. The pinned
donor command guard accepts float formats; Cordial's overlay extends integer
32-bit formats. Further native formats require explicit byte-width validation
in that overlay and pixel equivalence tests, never edits to the donor checkout.
The existing packed path must remain the fallback for unsupported layouts.
This is a source-audit direction, not an implemented path or measured gain.
