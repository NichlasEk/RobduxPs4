# Direct uniform packing experiment (2026-11-06)

The GPU-display baseline reports about 10.9 ms/frame in the inclusive uniforms
phase, including texture work, and about 2.9 ms in uniform upload. The experiment
packs directly into a unique mapped frame-upload slice instead of packing into
a CPU staging buffer and copying it into that slice. Stage prefixes are copied
completely; remaining block footprints and padding are zeroed, preserving short
UBO range tails. Descriptor ownership, frame budgets, alignment and fences stay
unchanged. No Roblox code or private data is part of this change.

The first candidate prevalidates bindings on the direct path before reserving
upload storage; invalid cases use the original error path. The second candidate
uses one common validation pass for both paths, retaining block source pointers,
lengths and generated texture-dimension patches before reserving storage. This
removes repeated reflection/name/range checks from the direct path.

Native run-4tw199_1 (first candidate) and run-vuhdabok (second) pass the full
Vulkan-validation graphics suite on the isolated GPU display. The queued pixel
fixture alternates copying/direct policies with changing uniform values and
checks both independently against expected pixels. The suite also covers named
UBOs, matrices, arrays, shared stages, binding ranges, deletion, short-range zero
tails/canaries, generated cube/rectangle dimensions and sampler-only programs.
All 88 host tests pass for both revisions; Rust release and 1,885 serial Rust
tests pass (38 ignored). Local logs: build/uniform-direct-*.log.

Both game experiments use the isolated GPU display, FIFO, guest vblank 60 Hz,
128 MiB optional texture cache and optional GPU packed-vertex cache. Lookup hints
remain disabled. Each experiment uses copy/direct/copy/direct, four 45-second
windows with 450 pointer events each (10 Hz), in one game process. No builds or
requested captures overlap accepted windows. Partial, wrong-policy and readback
records are excluded. Host emulator stage logging is disabled in both policies;
this experiment compares guest-side timing and presentation rate within each run.
The Orbis probe has no Cordial MCP endpoint, so its private file-control harness
supplies input and captures.

## First candidate

Run-wukpq24n gives 11.915/11.726/11.805/11.837 presentations/s in policy order.
Weighted copying/direct rates are 11.864/11.781, about -0.7%. Inclusive uniform
cost is 12.231/12.333 ms/frame. The upload subphase falls about 2.8 -> 1.27 ms,
but packing now writes outside that timer; that isolated decrease is not an
end-to-end improvement. This candidate is not accepted as an optimisation.

Raw windows: build/uniform-v1-{copy1,direct1,copy2,direct2}.json and
build/uniform-v1-ab-summary.json. Local candidate patch:
build/uniform-direct-candidate.patch, against commit 6934b48.
Measured ELF: build/uniform-direct-client.elf, SHA256
baa0daa8c17813cda59ce5922488c9de282cea5ca9cd232a134d3cfc5251358e.
Fresh captures confirm world/UI and W movement with release acknowledged.
Activity teardown and guest finalizers complete, emulator and compositor exit
0 with cleanup verified. Temporary diagnostic markers are removed.

## Second candidate and decision

Run-7bhubyy9, same-process 45-second windows:

| Policy | Frames | Presentations/s | Uniforms ms/frame | Upload ms/frame | Draws/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Copy 1 | 450 | 10.782 | 16.228 | 2.818 | 445.38 |
| Direct 1 | 450 | 10.822 | 15.936 | 1.193 | 441.60 |
| Copy 2 | 390 | 10.763 | 16.358 | 2.890 | 437.32 |
| Direct 2 | 480 | 11.294 | 15.498 | 1.285 | 432.28 |

The first pair improves only 0.36%; the second improves 4.93%, alongside
lower draw counts and changes in packing/presentation costs. This is not a
repeatable isolated FPS gain. The apparent upload-subphase saving is again
partly work moving outside that timer. Both experimental implementations are
rejected for production: all four modified source files are restored exactly
to 6934b48, including the fixture and diagnostic policy flag. The baseline
client and native fixture are rebuilt after restoration. No default changes.

Raw windows: build/uniform-v2-{copy1,direct1,copy2,direct2}.json and
build/uniform-v2-ab-summary.json. Reproducible local experiment patch:
build/uniform-direct-v2-candidate.patch, against 6934b48.
Measured ELF: build/uniform-direct-v2-client.elf, SHA256
8ce54a822c4e3abf26cf46f8094454f8c7dcba886f055f0377c4e733af3a5b79.
Fresh world/UI and movement captures are retained. The game completes teardown
and finalizers, with emulator and compositor exit 0 and cleanup complete.
The unrelated running emulator is untouched. No PKG or physical PS4 result.

## Short texture-lookup pilot; next experiment

After movement, with direct upload disabled, one 15-second scan/hint pair
completes at 10 Hz input. Each contributes 150 accepted frames. Scan/hint:
12.145/12.482 presentations/s, 5.512/0.881 ms lookup per frame, and
392.05/390.52 draws per frame. Raw records:
build/uniform-lookup-{scan1,hint1}.json. This is exploratory only; the 600-second
game observation ends during scan2 and the input harness times out. There is
no completed second pair and no usable scan2/hint2 result. The game itself
finishes normally. This pilot does not establish a repeatable FPS improvement.

Next: run the existing opt-in texture lookup hints on the isolated GPU display,
with enough observation time for scan/hint/scan/hint 45-second windows and
10 Hz input. Use the restored baseline code, retain cache policies and inspect
draw counts. Earlier Xvfb results are not a control for this display route.
All diagnostic policy/cache markers are removed; lookup hints stay opt-in.

## Uniform detail profiling (2026-11-07)

`/data/cordial-profile-uniform-detail` enables eight additional phases while frame
profiling is active. The default is off, independently of pack detail; disabled
phases perform no clock reads. Changing the marker resets interval timing and
upload counters, without changing rendering or cache policy.

| Phase | Scope |
| --- | --- |
| uniform_preflight | Entire capacity-only call, before actual upload |
| uniform_sources | Sampler sources, validation and texture capacity lookup, in both calls |
| uniform_layout | Reflected stage sizes, alignment and named block offsets, in both calls |
| uniform_pack | Zeroing, stage copies, generated dimensions, block checks and copies |
| descriptor_write | Vulkan descriptor update calls for stage buffers, blocks and images |
| descriptor_bind | Vulkan descriptor-set bind call |
| uniform_reserve | Uniform-only frame-slice and snapshot reservation |
| uniform_copy | Copying uniform bytes into the mapped slice |

These are inclusive wall times. Preflight overlaps sources/layout and texture
lookup; texture lookup also occurs in texture snapshots. Do not sum parent and
child phases. `uniform_upload` retains its existing allocation/copy scope;
`uniforms` includes all of the above and texture work. The previous handoff's
17.7 ms description as uniform upload alone was incorrect and is corrected.

The Orbis probe has no Cordial MCP endpoint. The existing private file-control
interface supplies 10 Hz pointer input; proprietary client code and session
contents remain untouched. This change is instrumentation, not an FPS gain.

### First split: repeated same-process windows

Horse Trials run-v_uprdm_, isolated GPU display, FIFO/60 Hz, 128 MiB texture
cache and GPU packed cache enabled; lookup hints and typed packing off, UNORM8
on. Separate join/world warmups excluded. Each 45-second window has 450 pointer
events. No builds or captures overlap accepted windows; wrong-policy, partial,
readback and present/fence-error records are excluded.

| Detail | Frames | Presentations/s | Inclusive uniforms ms/frame | Upload ms/frame |
| --- | ---: | ---: | ---: | ---: |
| Off 1 | 510 | 11.925 | 12.284 | 2.614 |
| On 1 | 480 | 11.641 | 12.845 | 2.751 |
| Off 2 | 450 | 11.999 | 12.043 | 2.573 |
| On 2 | 510 | 12.009 | 12.539 | 2.635 |

| Detail phase | On 1 ms/frame | On 2 ms/frame |
| --- | ---: | ---: |
| Preflight (overlapping) | 1.240 | 1.218 |
| Sources (overlapping texture lookup) | 2.348 | 2.317 |
| Layout | 0.055 | 0.054 |
| Packing | 0.397 | 0.387 |
| Descriptor writes | 0.510 | 0.498 |
| Descriptor bind | 0.016 | 0.016 |
| Texture snapshots (inclusive) | 6.337 | 6.199 |

Detailed clocks visibly affect component totals; they stay off by default.
Layout and descriptor batching are not promising large targets in this scene.
Texture snapshots and upload remain larger. The second diagnostic revision
therefore splits uniform_upload into uniform_reserve (frame-slice and snapshot
reservation) and uniform_copy (memcpy into mapped storage). Both are gated by
the same marker, and exclude vertex fallback uploads.

Native Vulkan validation run-pv8h3e8e passes, together with 88 host tests, Rust
release and 1,885 serial Rust tests (38 ignored). The fixture checks independent
pack/uniform clock gating. Fresh world and W-movement captures confirm movement;
key release acknowledged. Raw windows: build/uniform-detail-{off1,on1,off2,on2,summary}.json.
First measured ELF SHA-256:
`1aa82e7b7a7ad37a7b6fea8c4ecd3fb60ca0ac77fdfbd18b425bd26377f3be5f`.

### Second split: reservation versus copying

Run-57ev4dbg uses the same method and policies in a fresh game session. Different
world/server work means absolute FPS must not be compared against the first run.

| Detail | Frames | Presentations/s | Upload ms/frame | Reserve ms/frame | Copy ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off 1 | 480 | 10.802 | 2.625 | off | off |
| On 1 | 450 | 10.693 | 2.709 | 1.115 | 1.554 |
| Off 2 | 390 | 10.422 | 2.832 | off | off |
| On 2 | 420 | 10.584 | 2.747 | 1.138 | 1.567 |

Both costs repeat. Own-code disassembly of map_vertices shows snapshot fields
written directly into the destination and one 1,408-byte texture-record clear;
the compiler already removes the apparent stack snapshot copy. No Roblox binary
was inspected. Do not propose removing a copy absent from the compiled code.

Final instrumentation native Vulkan validation run-_ona20r0 passes; all 88 host
tests pass again. Rust release/serial tests passed for the preceding revision;
the second revision only adds the two C timing scopes. Measured ELF SHA-256:
`110357183d10652682761759dc422a00e030f3f19d4a5a4167460be04d8855bd`.
Raw windows: build/uniform-split-{off1,on1,off2,on2,summary}.json.

This selects a fresh GPU-display control of the existing optional upload-page
retention, previously rejected on the older display route. No new retention
implementation or default change is implied by the component timings.

### Existing page-retention control on the GPU display

Immediately after the second split, in the same fixed view and process, four
more 45-second/450-event windows compare transient/retained/transient/retained.
Uniform detail stays on throughout; other policies remain fixed. This directly
checks whether fewer Vulkan allocations improve the whole frame.

| Policy | Frames | Presentations/s | Reserve ms/frame | Copy ms/frame | Page creates/frame | Page reuses/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Transient 1 | 450 | 11.087 | 1.069 | 1.551 | 10.000 | 0 |
| Retained 1 | 360 | 8.992 | 0.587 | 7.992 | 0.003 | 10.158 |
| Transient 2 | 420 | 11.126 | 1.073 | 1.535 | 10.887 | 0 |
| Retained 2 | 360 | 9.137 | 0.581 | 8.043 | 0 | 10.018 |

Retention reduces reservation time by about 0.49 ms, but adds about 6.5 ms to
uniform copying and reduces FPS by 18.9%/17.9%. The existing transient default
is retained. This rejects page retention for this shadPS4 scene on the current
GPU display, rather than relying on the older Xvfb result. It does not establish
which policy wins on physical PS4. Extra tracked-memory write cost is a
hypothesis consistent with previous write-watch findings; these timers alone
do not identify the kernel or emulator fault handler responsible.

Retained upload storage peaks at 11 MiB at reporting boundaries; transient
storage is zero at those post-retirement boundaries (not a zero in-frame peak).
Page-create/reuse rates use differences of cumulative counters and the frames
between endpoints. Raw windows: build/uniform-retain-{transient1,retain1,transient2,retain2,summary}.json.
Fresh W movement and automatic key release verified after restoring transient
policy. Diagnostic/cache markers removed. No default rendering change, new PKG
or physical-console result. Next: attribute tracked mapped-write costs in the
emulator before changing memory protection, reuse rules or copy primitives.

Both game runs complete activity teardown and guest finalizers. All four native/game
emulators and isolated display wrappers exit 0 with cleanup complete.

## Write-watch attribution follow-up (2026-11-07)

[Emulator timing and independent repeat](../emulator/PAGE_WATCH_TIMING.md)
locate ~2,400 handled write faults/frame and ~15.3 ms inclusive handler time
with retained uploads, versus almost no handled writes with transient pages.
These are all tracked mappings, not uniform-copy-only counters; nested timings
overlap. Transient remains the default. No new performance gain is claimed.
