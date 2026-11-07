# Vertex conversion measurements and UNORM8 path (2026-11-06)

## Locate the cost

Detailed pack profiling now subdivides `pack_execute` into `pack_prefix`
(unused prefix zeroing), `pack_exact` (exact attribute copies), `pack_constant`
(disabled constant attributes), and `pack_convert` (remaining enabled layouts,
including conversions, defaults and instancing). These attribute-level clocks
share `/data/cordial-profile-pack-detail`; no new clock reads occur when it is
off. Parent and child phases overlap and must not be added together.

Horse Trials: Eventing run-cgfk_1v3: four same-process 45-second/450-event windows
at 10 Hz, detailed clocks off/on/off/on. Presentations/s:
11.692/11.750/11.827/11.633. The two detailed windows report:

| Component | First ms/frame | Repeat ms/frame |
| --- | ---: | ---: |
| Generic enabled conversion | 3.634 | 3.680 |
| Prefix zeroing | 1.579 | 1.583 |
| Exact attribute copying | 1.192 | 1.198 |
| Constants | 0.000 | 0.000 |

There are no constant-attribute calls in these accepted windows. The generic
path dominates; this motivated a narrow normalized-byte candidate. Timing
on/off does not establish a consistent FPS effect and is not an optimization.
Native run-jtvfu_23 passes Vulkan validation and checks active/inactive detailed
counters. All 88 host tests, Rust release and 1,885 serial Rust tests pass
(38 ignored). Raw data: build/pack-kernels-{off1,on1,off2,on2,summary}.json.

## Accepted narrow change

Normalized `GL_UNSIGNED_BYTE` attributes use a 256-entry, 1 KiB constant float
table computed with the same double division and float rounding as the generic
path. Eligibility requires enabled non-instanced float input, equal source and
reflected component counts, and vertex rows matching the draw count. Scalar
controls, missing-component defaults, instanced layouts and other formats keep
the generic path. Unaligned buffers remain legal through `memcpy`.

The final default is enabled. During frame profiling,
`/data/cordial-pack-unorm8-disable` restores the old division path. `pack_unorm8`
reports policy; `pack_unorm8_bytes` counts converted output bytes cumulatively.
Cache keys include policy and a policy change clears the CPU packed cache.
Immutable snapshots, original vertex addressing, prefix zeroing, fences and
memory budgets are unchanged.

Native byte comparisons cover all 256 inputs across widths 1-4, unaligned
stride-5 input, missing-component defaults and instance fallback. Candidate
run-akoh4_1k and final-default run-mjrs9dpd pass the full graphics suite with
Vulkan validation, including pixel and queued-lifetime checks. All 88 host tests
pass for both builds. Rust release and 1,885 serial tests pass (38 ignored).
Local logs: build/unorm8-*.log and build/unorm8-final-*.log.

## Same-process game comparison

Run-3vq1lx2z, Horse Trials: Eventing. Isolated GPU display, FIFO, guest vblank
60 Hz, optional 128 MiB texture cache and GPU packed cache enabled; texture
lookup hints and GPU allocation recycling disabled. Detailed pack clocks on
in all windows. Four 45-second windows each have 450 pointer events (10 Hz).
Camera/avatar fixed, no builds or requested captures during accepted windows.
Partial, wrong-policy, readback and timing-error rows are excluded. The
standalone Orbis probe has no Cordial MCP endpoint; the existing private
file-control harness supplies input and captures.

| UNORM8 | Frames | Presentations/s | Conversion ms/frame | Execute ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off 1 | 510 | 11.568 | 3.565 | 6.081 | 431.92 |
| On 1 | 480 | 11.721 | 3.364 | 5.870 | 432.74 |
| Off 2 | 480 | 11.501 | 3.595 | 6.121 | 432.30 |
| On 2 | 450 | 11.683 | 3.415 | 5.932 | 433.60 |

Conversion cost falls 0.202/0.180 ms in both pairs; the candidate processes
70,670,368/67,321,264 output bytes between accepted endpoints. Weighted rate
is 11.53584 -> 11.70257 presentations/s (+1.45% observed). Both pairs improve,
but the live-world variation means this is a small measured benefit, not a
promise of that gain in every scene or on physical PS4. The dominant remaining
conversion work needs a different optimization; do not attribute its whole
3.4 ms to normalized bytes.

Raw data: build/unorm8-{off1,on1,off2,on2,summary}.json. Candidate measured ELF:
build/unorm8-measured-client.elf, SHA256
61bc5d087938631c7ab7fb1b22459c809568f0ba5cb98882638b9ef624def33f.
Final-default ELF: build/orbis-loader-opt/linker/client_probe.elf, SHA256
24fcae9550f581609c48764f5d22727b048da45176b7d7e674f1cbe42a7e15f9.
The final build changes default selection/diagnostic marker and the default
assertion only; the measured fast algorithm is unchanged. Game captures:
build/frame-split-unorm8-{world,movement}.png. W and automatic release verified.
No new PKG or physical-console performance result.

An attempted launch run-0n78zkog was refused by the private session lock while
the prior observation was finishing; no guest started. Its owned compositor
exited 0 with cleanup verified, and the measured retry started after lock
release. Both measured runs have their own staged data roots; session contents
remain private. Diagnostic/cache markers removed.

Both measured game runs complete Activity teardown and guest finalizers; emulator
and owned compositor exit 0 with cleanup verified. Final-default native validation
also exits 0 and cleans up. Unrelated emulator sessions are untouched.

## Typed attribute dispatch candidate (2026-11-07)

`/data/cordial-pack-typed` enables an opt-in conversion kernel during profiling;
its default remains off. Type, normalization and integer/float dispatch move
outside the vertex loop. Unaligned loads use memcpy; double division, signed
minimum clamping, float rounding and missing-component defaults match the
reference path. Float bits, including NaNs, are preserved. Existing exact-copy
and UNORM8 paths take precedence; instancing and mismatched row counts retain
the fallback. Original vertex IDs, prefix zeroing and GPU lifetime gates remain
unchanged. Policy participates in packed-cache keys and toggling clears the
CPU cache. `pack_typed_bytes` is a cumulative activity counter.

Horse Trials run-tbsvuc8r, same fixed view and process, 45-second windows with
450 pointer events (10 Hz), FIFO/60 Hz on the isolated GPU display. A separate
45-second world warmup is excluded. UNORM8, 128-slot texture cache, GPU packed
cache and detailed clocks stay enabled. Allocation recycling and texture lookup
hints stay off. No builds or captures occur inside accepted windows.

| Window | Frames | Presentations/s | Convert ms/frame | Execute ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| off1 | 480 | 11.529 | 3.131 | 5.522 | 425.77 |
| on1 | 420 | 11.255 | 2.245 | 4.715 | 433.30 |
| off2 | 480 | 11.510 | 3.166 | 5.604 | 434.03 |
| on2 | 480 | 11.589 | 2.229 | 4.682 | 428.35 |
| off3 (unpaired) | 450 | 11.315 | 3.210 | 5.685 | 426.77 |

Conversion saves 0.886/0.937 ms (28.3%/29.6%) in the completed pairs, but
whole-frame FPS changes -2.38%/+0.68%. The default stays off: there is no
repeated FPS gain. Typed byte counters advance by approximately 0.96/1.01 GB
between accepted endpoints in enabled windows and stay flat when disabled.
The 600-second observation limit ended the client normally during on3; its
control request timed out and no on3 window is accepted. Do not treat off3
as a third pair. Other host load remains a possible source of variation.

Native Vulkan validation run-zv4pjfj2 passes. Scalar/typed comparisons cover
seven source types, normalized/raw values, float/signed/unsigned shader inputs,
source and shader widths 1-4, unaligned 17-byte strides, edge bit patterns and
instance fallback. All 88 host tests, Rust release and 1,885 serial Rust tests
pass (38 ignored). Both emulator runs and display wrappers exit 0 and clean up;
game teardown and guest finalizers complete. Diagnostic/cache markers removed.
World capture: build/frame-split-typed-pack-ready.png. A fresh post-measurement
movement check was not completed before the observation limit; native rendering
validation is not a substitute for that check or for a physical PS4 test.

The Orbis probe has no Cordial MCP endpoint, so the existing private
control-client.py input interface was used. No proprietary client changes,
new PKG or physical-console test. Raw windows and summary:
`build/typed-pack-{off1,on1,off2,on2,off3,summary}.json`.
Measured client ELF: `build/orbis-loader-opt/linker/client_probe.elf`, SHA-256
`54dc80c0af8cfcc760c404fab3b06d64c2c69b5960e5a9a20120c64250b5f499`.

Correction (2026-11-07): ~17.6-17.8 ms/frame is inclusive uniforms, including
texture work. Uniform upload alone is about 3.5 ms/frame. Investigate the split,
with repeated controls and shader-visible correctness checks before changing
its caching or lifetime rules.
