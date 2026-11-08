# Combined completed GPU allocation reuse

> Lifecycle correction: the deferred-flip marker and cached profile flag did
> not prove the native swapchain mode after a game join. A later audit found
> synchronous submit/wait counters in these runs despite that flag. The measured
> CPU/FPS controls remain recorded results, but they do not establish behaviour
> with effective deferred flips throughout. See [DEFERRED_FLIP.md](DEFERRED_FLIP.md)
> for the recreated-display fix and repeated controls.

This control keeps scaled native vertex fetch/fixed-width copies enabled and
switches only `/data/cordial-gpu-packed-recycle`. The existing implementation
refills an invalid exact-size allocation only after every recording owner has
released it. Existing 512-slot/64 MiB limits remain. No rendering or ownership
code changes in this experiment. The real packed-recording host test passes
again, including two-owner invalidation, rejection until both complete, reuse,
budget and disable cleanup. The unchanged renderer's full native validation is
recorded in SCALED_VERTEX_FETCH.md (run-7sx6dmfk).

## Observation budget correction

The previous recommendation to request 720 seconds did not match the actual
bounds. The first launch was rejected before starting a guest because both CLI
and client probe capped observation at 600 seconds. After correcting that,
the independent CLI emulator-timeout cap of 720 rejected the requested 810.
Both rejected display wrappers cleaned up normally; neither ran the game.

The CLI and guest now accept observation durations 1–900 seconds, retaining
the five-second default and explicit rejection outside the bound. Per-probe
emulator timeout accepts 1–1200, retaining its 30-second default. Use an explicit
timeout with startup/teardown margin (this run: 720 observation, 810 timeout).
CLI values 901 and 1201 are verified rejected. The client probe rebuild and
Cargo release/full serial workspace checks pass. This is a test-harness change,
not an FPS optimisation or a change to any in-game pacing.

The standalone Orbis probe has no Cordial MCP endpoint, so the established
private file-control harness supplies input/captures. No compositor injection.

Measured client ELF SHA256:
`e25286de55eb0aa06fa5405b48cba4030fd28807cf97c7dfd25df4f298abf018`

## Controlled configuration

Run-mxpb261s uses four 45-second windows after 15-second warmups, 10 Hz input,
first partial rows excluded. Scaled native fetch, GPU packed cache, snapshot
pool, frame pipeline, deferred flip, owned texture transitions, 128 MiB texture
cache, sampler variants and uniform detail remain enabled. Only GPU allocation
recycle switches off/on/off/on. Pack detail, typed CPU packing and prefix-zero
suppression are off in the accepted windows. No builds/captures overlap them.

Audit note: `/data/cordial-pack-typed` remains a separate opt-in, as documented
in VERTEX_CONVERSION.md. It was not enabled in the recent native-fetch controls;
those controls compare against the actual non-typed CPU fallback, not every
previous CPU optimisation combined. Do not describe the configuration as
'all optimisations enabled'. Native fetch still bypasses eligible scaled and
normalised conversions; typed packing can target the remaining fallback work.

## Results

| Recycle | Frames | FPS | Pack ms/frame | Draw ms/frame | Queue present ms/frame | Reuses/frame | Fresh uploads/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| off A1 | 870 | 19.855 | 9.155 | 23.333 | 10.794 | 0 | 10 |
| on B1 | 840 | 19.756 | 7.638 | 21.924 | 11.823 | 10 | 0 |
| off A2 | 840 | 19.936 | 9.151 | 23.406 | 10.428 | 0 | 10 |
| on B2 | 840 | 19.748 | 7.679 | 21.951 | 12.272 | 10 | 0 |

Fresh uploads are total upload deltas minus reuse deltas over matching counter
endpoints. All four windows keep about 185.6 GPU cache hits/frame, zero fallback
increments, and peak GPU cache allocation 41.967 MiB. Draw counts stay about
423.6/frame. Reuse saves 1.517/1.472 ms packing time, but total FPS is slightly
lower in both pairs as present waiting increases. This is a component-cost
reduction, not a meaningful FPS gain; leave default off.

Rendering and W movement are visually verified, with automatic key release.
After movement, a full separate 45-second detail window accepts 840 frames at
19.779 FPS. Its changed view is diagnostic only: draw 19.166 ms, pack 5.474 ms
(execute 3.085, prefix 1.240, exact 1.381, float conversion 0.386, scaled
conversion zero, GPU bind 1.170, allocation 0.855); uniforms 7.154 ms (upload
2.108, reserve 0.827, copy 1.242); retirement 3.846 ms (pages 2.568, textures
1.053), QueuePresent 14.946 ms. Parent/child intervals overlap: do not add them.

The full 720-second observation, guest finalizers/Activity teardown, exit zero
and runner/display cleanup pass. All eleven experiment markers were removed.
Raw evidence stays local under `build/combined-recycle-*` and the run directory.
No proprietary inputs or screenshots are committed. No physical PS4 test.

## Next combined candidate

Keep native fetch and completed GPU reuse active, then test typed fallback
packing plus prefix-zero suppression as a repeated bundle. The larger-upload-
page experiment in UPLOAD_PERFORMANCE.md previously saved retirement time but
was rejected for lack of FPS gain in the older combination. If remaining CPU
work still misses the frame-time target, reassess that bounded 4 MiB page path
with these accumulated savings, validating current owner/pool behaviour and
pixels before controls. Individual CPU savings can disappear into present waits;
only repeated complete-scene FPS and movement prove the 30 FPS gate.
