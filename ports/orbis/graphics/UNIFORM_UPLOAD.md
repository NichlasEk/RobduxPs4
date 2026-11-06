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
