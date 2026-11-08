# Typed diagnostic dispatch cache

Each generated GL wrapper can retain its resolved function pointer instead of
searching the fixed provider table on every invocation. Pointer publication and
loads are atomic; the target functions do not change during the process.
Only code addresses are cached. The wrapper still reads the current GL context,
executes the pending-resource guard, logs, validates and invokes the function.
No GL return value, resource handle, buffer content or context state is cached.

The cache is enabled by default. With frame profiling enabled, the diagnostic
marker /data/cordial-dispatch-cache-disable restores uncached dispatch at a
frame boundary. Removing it restores the default. FRAME_TIMING reports dispatch_cache and cumulative
dispatch_lookups (actual wrapper-side name resolutions). An internal native-test setter returns the prior policy.

The native fixture checks off/on/off/on resolution counts, mutable GL error
results, current-context switching, double/float/pointer signatures and identical
GPU pixels. The process-lifetime function cache may remain populated while off;
the off path deliberately resolves every invocation again for a real control.

This does not change the async-fence policy or enable multi-frame execution.
See PERFORMANCE_30FPS.md for the target and the audited overlap prerequisites.

## Repeated game comparison before default promotion

Horse Trials, shadPS4 run-najrypig, FIFO/60 Hz, 1280x720, transient uploads,
GPU packed cache and 128 MiB texture cache enabled, uniform detail enabled,
async sync disabled. Four complete 45-second periods, each with 450 pointer
input events (10 Hz). First transitional record discarded; capture/readback
and error records excluded. API timing/count partitions match exactly.

| Period | Accepted frames | FPS | 30-frame window FPS range | Draws/frame | Other API ms/frame | Buffer API ms/frame | Name resolutions/frame |
| --- | ---: | ---: | --- | ---: | ---: | ---: | ---: |
| Off 1 | 480 | 10.971 | 9.627–11.763 | 429.23 | 9.896 | 5.999 | 19412.44 |
| On 1 | 510 | 12.510 | 11.845–13.433 | 426.40 | 0.850 | 3.094 | 0 |
| Off 2 | 450 | 11.129 | 10.585–11.840 | 426.38 | 9.676 | 5.873 | 19337.32 |
| On 2 | 480 | 12.209 | 11.042–13.751 | 433.34 | 0.849 | 3.897 | 0.047 |

Paired observed gains: 14.03% and 9.70%. Draw counts are close, not identical;
these are scene-specific emulator results under host contention, not a universal
speedup. Name-resolution rates use cumulative-counter deltas over subsequent
accepted frames. Rare first uses can still resolve once with caching enabled.
Screenshots outside timing windows verify world rendering and forward movement;
control acknowledges automatic key release. The slow-connection UI warning
was present before and after the comparison; no networking improvement is claimed.
All experiment markers were removed after movement.

Initial candidate integer_vertex_probe run-linyr10l passes the full native GPU
fixture with Vulkan validation, including the cache tests. All 91 host tests pass.
Only client_probe and integer_vertex_probe Orbis build targets are claimed.
The standalone Orbis probe has no Cordial MCP endpoint, so its existing private
file-control harness supplied input and captures, without compositor input.

Initial candidate ELF SHA256:
- client_probe: f217f294bff63ee8b9cafe56518a556dc3ef2a9cb62ade1f6fde2580357632e3
- integer_vertex_probe: 0c76aa04753c1f80b4b0fa747902c8c2f560beb3ad8e2516cee60a27644a79d5
- Emulator build/emulator-fd-build/shadps4-buffer-fault-wide:
  d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476

The initial candidate used an enable marker and default-off policy. Final code
uses default-on and the disable marker documented above. Raw local logs and
screenshots remain uncommitted. No new PKG or physical-console result.

## Final default-on native artifact

Final integer_vertex_probe run-4xcugrym passes the full GPU fixture with Vulkan
validation, including off/on/off/on mutable-error, context and identical-pixel
checks. Both native runs exit zero and their isolated displays clean up.
The initial game run-najrypig completes observation, activity teardown and guest
finalizers with emulator exit zero and display cleanup.

Final ELF SHA256:
- build/orbis-loader-opt/linker/client_probe.elf:
  f2cf8b5698eb8543cb1b0663940094230b157ded4a03f1e14cb0b3366d6e127a
- build/orbis-loader-opt/graphics/integer_vertex_probe.elf:
  bd3ee418bdb639b894145a5134fe7151cc3408151e4c83de851f7167043da1ac

## Final default-on game comparison

Run-8vbv_r_6 repeats four complete 45-second, 450-event periods with the final
ELF. Startup world records show dispatch_cache=1 without an enable marker.
The disable marker supplies the off controls; other policies match the initial
comparison. Draw counts stay at 427.80–427.83/frame across all four periods.

| Period | Accepted frames | FPS | 30-frame window FPS range | Other API ms/frame | Buffer API ms/frame | Name resolutions/frame |
| --- | ---: | ---: | --- | ---: | ---: | ---: |
| off1 | 420 | 10.485 | 9.613–11.465 | 9.912 | 5.398 | 19317.892 |
| on1 | 510 | 12.090 | 11.183–12.418 | 0.817 | 3.563 | 0.000 |
| off2 | 450 | 10.663 | 10.000–11.317 | 9.661 | 5.294 | 19317.971 |
| on2 | 450 | 12.107 | 11.686–13.142 | 0.826 | 3.611 | 0.000 |

Paired observed gains are 15.31% and 13.54%. API group sums are exact,
async sync remains disabled, and enabled resolution deltas are zero. Captures
outside the measurements again verify world rendering and forward movement;
automatic key release is acknowledged. This repeats the cache benefit on the
final artifact, while the absolute rate remains around 12 FPS, below the gate.

## Next-cost sample (not part of the FPS comparison)

After the movement check, a separate 45-second/450-event sample with pack and
uniform detail enabled accepted 570 frames. Camera position differs from the
control series. Default dispatch cache, GPU packed cache and 128 MiB textures
are enabled; async sync is off. Draw 34.405 ms contains uniforms 17.663 ms and
packing 7.932 ms. Texture frame lookup is 6.172 ms; uniform source preparation
5.117 ms and preflight 2.587 ms overlap other nested measurements. Packing
execution 5.515 ms contains prefix zeroing 1.092, exact copy 1.194 and generic
conversion 3.128 ms. These nested intervals must not be added as independent
costs. This is a diagnostic sample, not another speedup measurement.

Next inspect repeated texture lookup and sampler-source work before pursuing
smaller conversion savings. Earlier lookup hints alone did not establish a
frame-rate gain; do not promote them on this timing attribution. Any stronger
index/reuse design must preserve full snapshot keys, mutation invalidation,
frame retirement and render-target correctness, then repeat the game controls.

Final game run-8vbv_r_6 completes the observation, activity teardown and guest
finalizers, with emulator exit zero and isolated-display cleanup. All temporary
cache/profile markers were removed after the separate detail sample. No test
emulator or isolated display is left running by these runs.
