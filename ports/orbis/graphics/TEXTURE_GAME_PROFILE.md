# Physical in-game texture profile, 0.72

On 2026-11-22 the user confirmed that the menu was much faster and entered a
game on the physical PS4. The remaining report was slow loading and pale,
grid-like 3D surfaces while the HUD retained colour.

A 79.513-second frame-report window contained 97 presented images. Nested
phase timers measured 55.591 seconds in drawing, including 51.163 seconds in
texture snapshot handling. Do not add these nested times together. Presentation
took 1.132 seconds and compressed-texture decoding 0.001 seconds in this window.
These are elapsed adapter timings, not per-thread CPU-time measurements.

Across the same window, texture snapshot builds increased by 197 and cache
budget admission failures by 97. Rejected allocation bytes increased by
1056999424; this sums repeated admission attempts, not unique downloaded data
or a measured network transfer. There were no slot-capacity rejections. The
configured texture cache budget was 64 MiB, with the extended budget disabled.
The largest rejected allocation was 16 MiB. Cache hits still increased by
30051, so caching was active rather than globally broken.

Three brief stack samples found the render thread in `ps4glPackThin32Mode`
under `uncached_texture_snapshot`, then in `memcpy` twice. Together with the
timers and admission counts, this identifies rebuilding/uploading texture
snapshots as a major remaining cost. A cache-admission rejection happens after
use of a snapshot; by itself it does not establish that a texture was omitted
from rendering. A controlled larger-budget or improved-admission comparison
remains necessary before claiming an exact fix.

A debugger read of this application's own linear VideoOut buffer produced a
1280x720 image. A second capture paused the process for 0.917 seconds, preserved
the same VideoOut metadata throughout the read, and detached successfully.
The performance window above precedes these captures. Private screenshots and
raw logs stay in ignored local build artifacts, not in this repository.

The image shows a coloured HUD and blue sky with pale grid-patterned geometry
and white objects. It does not establish a global grayscale conversion or prove
why the 3D materials look this way. Our unbound 2D fallback is solid black, not
a grid. Texture/material correctness requires separate validation against the
expected scene; the cache-performance finding does not resolve that question.
