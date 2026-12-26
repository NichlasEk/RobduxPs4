# Reusing invalidated CPU vertex-cache storage

> Runtime 1.11 enables CPU recycling by page capacity with a 64 MiB budget
> in the normal GL bridge. See [the runtime measurements and controls](../../../EXPERIMENT.md#2026-12-26--robdux-ps4-graphics-performance-runtime-111).
> The original live profiling experiment below retains its opt-in controls.

`/data/cordial-cpu-packed-recycle` is a default-off profiled-game experiment.
It retains up to 32 invalidated CPU packed-vertex payload allocations and
reuses only exact sizes. A full pool replaces its oldest idle block so obsolete
sizes cannot permanently exclude newly hot sizes. Every reuse runs the packer again, establishes the new
key/reference counts and receives a fresh token. It never treats stale bytes as
a valid cache hit.

Live CPU cache payloads and idle allocations share the existing 64 MiB budget.
A miss frees idle storage before making room by the existing LRU eviction path.
Pool exhaustion and allocation failure retain the uncached fallback without
inventing a GL error. Disabling the marker frees idle allocations while keeping
valid cache hits; cache reset/destruction frees both. The default remains fresh
allocation/free. The separate GPU cache, its budget, pins and fence-owned
lifetimes are unchanged.

CPU payloads are synchronously copied into separate GPU allocations before
commands bind them. CPU reuse is therefore permitted after CPU cache invalidation,
independently of the GPU copy's lifetime. This is not permission to refill a
pending GPU allocation. Host and native tests exercise this distinction.

## Verification

All 105 host tests pass. The new test links the real pack/cache/invalidation
code with a failing allocator: exact-size reuse succeeds without allocation,
source updates replace old values, previously copied output stays unchanged,
live hits are preserved, different sizes take the existing fallback, combined
live/idle bytes stay within 64 MiB, and disable/reset fully clean up. The same
test passes ASan/UBSan with leak checking. Cargo release and full serial
workspace tests pass.

Native Vulkan-validation run `run-2b7c7bpx` passes the full fixture. Its stronger
pixel test refills CPU storage before waiting for an already-queued GPU draw:
the old GPU colour survives, then the new draw uses the updated colour. The
CPU cache byte/layout/refcount/eviction suite also runs with recycling enabled,
including reused GL names and mapped-buffer rejection. Guest pass, exit zero,
runner/display cleanup and no Vulkan validation error markers are verified.
Earlier fixtures `run-vyowo9c4` and `run-x53crkq3` passed before the final
oldest-idle replacement policy. The full-pool regression also passes ASan/UBSan.

Raw client inputs, session data and screenshots remain local. The standalone
Orbis probe has no Cordial MCP endpoint; established private file controls
supply input and captures. No physical PS4 or new package validation is implied.


## First pool candidate

Run `run-133ietu6` used an initial pool that did not replace entries when full.
CPU recycle off/on/off/on gave 25.308/27.937/24.774/27.143 FPS. The first on
window replaced nine fresh allocations/frame with nine reuses and no fresh
allocations; pack fell 6.396 to 4.605 ms and invalidation 2.289 to 0.062 ms.

The second on window exposed a retention-policy flaw: only 2.483 reuses/frame
and 7.497 fresh allocations/frame despite a combined live/idle peak below
49 MiB. Old differently-sized idle blocks occupied all 32 slots; new hot sizes
were freed instead of admitted. This motivated oldest-idle replacement and a
regression test with a full obsolete-size pool and forced allocator failure.
These numbers belong to the first candidate, not the corrected pool policy.
Rendering and W movement passed; raw before/after captures stay local.

## Corrected pool: preliminary control

Run `run-pypwk7sl` with oldest-idle replacement completed one off/on pair:
26.981/29.754 FPS, packing 6.233/4.793 ms and invalidation 2.344/0.061 ms.
Fresh CPU allocations fell from 10.031/frame to zero, with 10 reuses/frame.
The 480-second session ended normally during the second off measurement;
its input request then timed out. Guest finalisers/teardown, exit zero and
runner/display cleanup all pass. This is one pair only, not a repeated
30 FPS result; the complete series is rerun with a longer observation window.

## Reproduction and rollback

Use the established isolated `client_probe` runner with frame profiling and
private file controls. Keep these policies on for both sides of the CPU control:
`cordial-upload-pages-large`, `cordial-pack-typed`,
`cordial-pack-skip-prefix-zero`, `cordial-gpu-packed-recycle`,
`cordial-native-vertex-fetch`, `cordial-gpu-packed-cache`,
`cordial-profile-uniform-detail`, `cordial-texture-cache-128`,
`cordial-texture-sampler-variants`, `cordial-texture-owned-transitions`,
`cordial-frame-pipeline`, `cordial-defer-flip`, `cordial-snapshot-pool`.
Full API clocks stay enabled. The only control variable is
`cordial-cpu-packed-recycle`: absent/present/absent/present in the isolated
guest's `/data`, with 15 seconds warming then 45 seconds measured at 10 Hz
input per window. Exclude the first partial profile row. Keep the stableyard
camera fixed; movement and detailed packing profiling follow the four windows.

Removing `cordial-cpu-packed-recycle` restores fresh allocation/free on the
next policy poll and clears idle blocks. All experimental markers are removed
after the series. No default setting or package has been switched.

Final candidate client ELF SHA256:
`a0a327e0d1ab01768f0c6f1898adad9d9bb7ab73831541a7852b3e39c2f1f404`.
Native fixture ELF SHA256:
`aded0366b2012317bd07d8c8a4fe4db95a13179710d5f119c3111bcdcd217818`.

## Complete corrected-pool controls

Run `run-u32rldi_` repeats off/on/off/on in the established Horse Trials
stableyard view, with full API timing and the combined policies above. Each
window follows 15 seconds warming and measures 45 seconds at 10 Hz input;
first partial rows are excluded. No builds or captures occur within windows.

| CPU recycling | Frames | FPS | Pack ms/frame | Invalidation ms/frame | Fresh allocations/frame | Reuses/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Off | 1230 | 28.340 | 5.295 | 1.896 | 7 | 0 |
| On | 1260 | 29.048 | 4.194 | 0.069 | 0 | 7 |
| Off | 1230 | 27.979 | 5.243 | 1.970 | 7 | 0 |
| On | 1350 | 30.639 | 4.172 | 0.067 | 0 | 7 |

Paired FPS gains are +2.50% and +9.51%. The two on windows together measure
29.850 FPS. The earlier corrected-build on window measured 29.754 FPS. This
meets the approximately-30-FPS milestone in this measured shadPS4 scene; it
is not a locked 30 FPS floor, proof for other scenes, or physical PS4 evidence.
Draw count stays 426.81–426.87/frame across all four windows. Every accepted
row has actual native deferred flip enabled and zero synchronous flip waits;
GPU packed fallbacks stay zero. Live plus idle CPU payloads peak at 57.871 MiB,
inside the unchanged 64 MiB limit. Both on windows maintain zero fresh CPU
allocations, fixing the first candidate's loss of reuse.

Before/after captures show the rendered stableyard and forward avatar movement
after a one-second W press with acknowledged release. All experiment markers
are removed after the series. Post-movement detail gives 1350 frames at
31.005 FPS, but the changed view is excluded from the milestone result.
Its nested timings are pack 3.565 ms (execute 1.892, allocate 0.008, bind 1.166),
uniforms 6.686, texture retirement 2.802, page retirement 1.364, buffer API
2.929 and pack invalidation 0.071 ms. These scopes must not be summed.

The full 600-second observation completed normally: guest finalisers and
activity teardown passed, emulator exit was zero, and runner/display cleanup
completed. Both corrected-run profiles have no experiment markers remaining.
