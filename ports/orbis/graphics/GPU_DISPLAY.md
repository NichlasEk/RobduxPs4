# Isolated GPU display for Orbis performance measurements

Use `ports/orbis/run-gpu-display.py` to run an emulator check on a private
GPU-backed Xwayland instead of Xvfb. It creates a headless sway output at
1280x720 and 60 Hz. It does not open a window on the user's desktop, inject
compositor input, or change the running desktop's settings. This improves the
host measurement environment; it does not change the PS4 program or predict
physical-console performance.

The wrapper needs `sway`, `swaymsg`, `Xwayland`, `dbus-run-session`, `glxinfo`
and access to a GPU render node. `--render-node` defaults to
`/dev/dri/renderD128`. The output directory must be new. Example using the
locally built diagnostic emulator:

```sh
python3 ports/orbis/run-gpu-display.py \
  --output-dir build/gpu-display-check \
  -- python3 ports/orbis/run-emulator.py \
  --emulator build/emulator-fd-build/shadps4-videoout-split \
  --build-dir build/orbis-loader-opt \
  --probe integer_vertex_probe --vulkan-validation \
  --emulator-videoout-timing --emulator-present-mode Fifo \
  --emulator-vblank-hz 60 --timeout-seconds 240 --visible
```

Here `--visible` tells the existing runner to use the wrapper's private display
instead of starting Xvfb. Do not omit it: doing so would test Xvfb again. The
wrapper checks the output mode and direct GPU rendering before launching its
command. It refuses a failed compositor or known software renderer. Diagnostic
emulator tracing requires the separately documented local emulator patch.

The wrapper gives the compositor its own D-Bus session, XDG directories and
short private runtime path. It closes that compositor after command success or
failure, forwards interruption to the command so the Orbis runner can clean up
its own emulator group, and checks that its display sockets have closed.
`result.json` records command/compositor status and cleanup; `outputs.json` and
`glxinfo.txt` record the verified display. An unexpected leftover runtime file
is retained and its directory reported rather than recursively deleted.

For Roblox, wrap the existing private `client_probe` invocation in the same
way and include `--visible`. Keep input at 10 Hz throughout measured windows.
The standalone Orbis probe has no Cordial MCP endpoint, so its private
`control-client.py` interface remains the input/capture path. Keep private
session and game files local. Do not run builds or request captures in accepted
measurement windows. Compare the same emulator, guest executable, workload,
cache policies, presentation mode and guest vblank frequency.

## Validation, 2026-11-06

Native run-i5osdbj7 passes the full graphics/pixel/cache suite with Vulkan
validation. Thirty minimal frames average 15.117 ms presentation and 0.983 ms
fence wait, with zero flip-trace errors. The preceding Xvfb fixture using the
same emulator binary averaged 31.760 ms presentation. This is a fixture result,
not Roblox gameplay FPS. The emulator and guest synchronization are unchanged.

Wrapper execution checks cover command exit 0, preserving command exit 7,
rejecting a nonexistent render node before launching the command, and SIGTERM
forwarding with child exit and compositor/socket cleanup. All 88 host tests,
Rust release and 1,885 serial Rust tests pass (38 ignored). Evidence is in
build/gpu-display-{native,host-tests,rust-build,rust-tests}.log and the smoke,
invalid-node and interrupt directories under build/.

## Roblox comparison

Fresh sequential runs compare Xvfb (run-tmjgbkx4) with the isolated GPU output
(run-7bh14zvo). Each run warms the world and both optional caches, then measures
two 45-second windows with 450 pointer events per window (10 Hz). Both use
FIFO and guest vblank 60 Hz. The lookup-hint experiment remains disabled.
No builds or requested captures overlap accepted measurement windows.

The emulator hash, guest eboot hash, staged-data hashes, guest libraries,
Android API/identity diagnostics, direct memory, readback mode and tracing
settings match exactly. The only intentional execution change is the host
display route. The unrelated emulator remains running in both. One GPU-state
snapshot in each run records 210 MHz/P8; these snapshots are not continuous
power/clock measurements.

| Display/window | Accepted frames | Presentations/s | Draws/frame | Guest present ms | Vulkan present ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Xvfb 1 | 330 | 8.108 | 433.94 | 33.681 | 24.440 |
| Xvfb 2 | 330 | 8.436 | 423.73 | 33.173 | 24.314 |
| GPU 1 | 510 | 12.123 | 429.62 | 8.327 | 0.189 |
| GPU 2 | 540 | 12.076 | 429.64 | 8.816 | 0.188 |

Weighted presentation rate is 8.269 -> 12.099/s, an observed 46.3% increase.
Guest QueuePresent falls 33.427 -> 8.578 ms/frame; the directly measured Vulkan
call falls 24.377 -> 0.188 ms/frame. All 1,710 accepted frames correlate to host
flip records with zero trace/status errors and consistent timing partitions.
Partial and readback-containing intervals are excluded.

This establishes that the host display route materially affected this shad
measurement. It is a sequential live-world comparison, not a deterministic
replay or a same-process toggle: draw counts and other wall-time phases vary.
Do not assign the entire FPS difference to one call or promise the same
percentage elsewhere. No guest code, fences, waits, PS4 PKG or physical-console
performance changed. Use this GPU route for the next performance investigations
and establish a new baseline; do not mix its timings with old Xvfb A/B controls.

Both private guest captures and captures of the actual isolated compositor
output show the world/avatar/UI and movement. Automatic key release is
acknowledged. The game runs finish Activity teardown and guest finalizers,
emulator exit 0 and cleanup_complete=true. The wrapper's command and compositor
both exit 0 with closed display sockets. Temporary cache markers are removed;
the initial manually started test compositor is also stopped. The unrelated
emulator is untouched.

Local raw records: build/display-{xvfb,gpu}-world{1,2}.json. Correlated summaries:
build/display-{xvfb,gpu}-summary.json and build/display-ab-comparison.json.
Wrapper evidence: build/display-ab-gpu/. Host captures:
build/display-gpu-compositor-{before,after}.png. These local game captures and
session files are not committed.

The new GPU baseline still spends about 62.5 ms/frame in the overlapping guest
GL categories, including about 10.9 ms uniforms and 8.7 ms vertex packing;
fence waits are 16.7-17.4 ms, not a physical GPU timer. Investigate those native
CPU paths next with same-process controls on this display route. Keep the
existing GPU lifetime and synchronization rules intact.
