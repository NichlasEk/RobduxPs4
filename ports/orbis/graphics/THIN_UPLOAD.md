# Thin tiled upload acceleration — 2026-10-30

The native mip uploader formerly called the OpenGNM coordinate routine for
every pixel. CPU samples identified surface addressing as a substantial cost.
`ps4gl-thin-upload.h` now queries the same oracle for the 64 local offsets and
one origin per 8x8 tile, then copies pixels using those offsets. No donor code,
archive, proprietary shaders or client binaries were modified.

Eligibility is deliberately narrow: DISPLAY_1D_THIN, 32 bits, one fragment,
8-aligned padded dimensions and independent slices. Other layouts retain the
original coordinate path. The local offsets must be a permutation of the 64
aligned pixel positions with origin zero. Capacity and overflow are checked
before writing. A tile-origin failure aborts the unpublished snapshot rather
than reporting success with partially written data. No persistent cache or new
heap allocation is introduced. Volume Z handling remains the existing explicit
slice stride; the donor padded-depth/sample issue is unchanged.

## Verification

Optimized build: `build/orbis-loader-opt`, RelWithDebInfo. Native GPU suite
`run-3_oqdqk3` passes with Vulkan validation. New synthetic controls compare
complete destination buffers to per-pixel reference output for widths
1,7,8,9,31,64,257,1024, odd heights, depths1/3, padding and guard bytes.
Six unsupported/invalid input variants must return fallback without writes.
Existing GPU mip, cube, volume and rendering controls also pass.

In this single emulator fixture, 1024x1024 packing measured53.680ms reference
versus1.645ms accelerated; depth3 measured154.873ms versus3.743ms. These are
microbenchmarks, not gameplay FPS or hardware timings. Host tests86/86 pass
(and the separate basic host suite2/2 passes).

Real client replay: `run-qje9170r`, bounded360s, saved private session, Zoo
Tycoon entered through the home UI. Observation completes, emulator exit0,
cleanup complete,736 presentations and13 input events. No VUID, RBXCRASH,
storage rejection or mip-upload failure. Counts are not an FPS benchmark. Fresh captures show textured world/avatar,
other avatars updating, and Escape opening the menu. D2000ms with keepalive
still does not visibly move the player. An earlier W test coincided with
initial spawn/data loading and cannot prove movement. Lighting, geometry and
billboard defects remain. No playable/physical-PS4 claim.

The standalone Orbis probe has no Cordial MCP endpoint; this run uses the
existing private platform `control-client.py` boundary. Captures and raw perf
samples remain ignored/local. No credentials or account state are committed.

Next: isolate the gameplay-key delivery separately from rendering performance;
allocator, mutex/TLS lookup and memory copies remain useful profiling leads.

## 2026-11-08: slice-major volumes

[VOLUME_SLICE_PACKING.md](VOLUME_SLICE_PACKING.md) records the newer default-on
volume path, checked against this same per-texel oracle. Bounded XY planes
precompute tile origins and finish one depth slice at a time, with 16-byte row
chunks only when the local permutation permits them. Two-dimensional and large
plane fallback paths retain the original traversal. The actual 128x128x64 volume,
edge tiles, padding and GPU volume pixels are covered. Repeated Horse Trials
candidate controls measure about +4.1% aggregate FPS and 1.3 ms/frame less
texture work; physical PS4 remains untested. The private rollback marker is
`/data/cordial-volume-slice-major-disable`.
