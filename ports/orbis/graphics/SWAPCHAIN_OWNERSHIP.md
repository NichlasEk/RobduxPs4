# Swapchain ownership prerequisite for frame overlap

2026-11-08. This is a correctness prerequisite, not a measured FPS gain or an
enabled multi-frame pipeline. Presentation remains blocking and existing native
safe-render waits remain necessary. The approximately 30 FPS gate is unmet.

## Reproduced failures

A host reproducer against the pinned, unmodified donor acquires both images,
then attempts a third acquisition with timeout zero. Both fence and semaphore
variants incorrectly return success and image zero. In the semaphore-only case
the donor calls DeviceWaitIdle and clears ownership; in the fence case it treats
the already-signalled acquisition fence as permission to reclaim the image.
Neither operation means the application has returned that image.

The first native regression run, run-k9hcdj_y, then exposed another error:
GetFenceStatus reports a newly created unsignalled fence as complete because
its label and expected value both start at zero. It also disregards CPU-only
acquisition completion when a GPU label is present. The test was retained and
the sync implementation corrected rather than relaxing the assertion.

## Implementation

The existing hash-pinned generator now adapts swapchain and sync translation
units alongside command and pipeline handling. Only Cordial's copied archive
replaces these members; donor sources and archive remain unchanged.

- Acquired images remain held until successful presentation. Acquisition
  fences are not retained, so callers can destroy them after completion.
- Exhaustion returns NOT_READY at zero timeout or TIMEOUT after a finite wait,
  leaving output index and supplied signals unchanged. There is no idle-based
  reclamation. Infinite timeout retains its forward-progress requirement.
- Presentation preflights the request, waits for binary semaphore readiness,
  propagates native flip failures and fills per-swapchain results. A failed
  flip poisons a private extended swapchain allocation; later acquisition or
  presentation cannot recycle uncertain ownership.
- The native flip helper owns the frame counter; the overlay removes the
  duplicate increment. Successful flip does not prove scanout has ended.
- Fresh fences start with expected value one and an unmatched label when
  unsignalled. Reset writes expected-minus-one, including at counter wrap.
  Status respects CPU completion before checking the GPU label, as wait does.

Reference contracts: [acquisition](https://docs.vulkan.org/refpages/latest/refpages/source/vkAcquireNextImageKHR.html)
and [WSI ownership](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html).
The backend's blocking presentation, serialized queue and shared epilogue
storage remain limitations. This change alone does not establish independent
command, descriptor, texture, query, upload or render-target lifetimes.

## Verification

94 host tests pass. The new tests execute generated public driver entry points:
swapchain tests simulate only clock, native flip and GPU-label completion;
fence tests substitute only allocation. They cover exhausted images, finite
deadlines, unchanged outputs/signals, destroyed acquisition fences, exact
reacquisition, pending GPU semaphore writes, flip failure, multiple result
slots, fresh/reset fences, CPU/GPU completion and wrapped counters.
Both new tests also pass ASan/UBSan with leak checking.

Native run-y0k_ah61 passes with Vulkan validation and exits zero; isolated GPU
display cleanup completes. Its new fixture acquires images 0/1, destroys the
completed acquisition fences while retaining images, rejects a third zero
timeout acquisition, and times out at 1 ms (observed 1063 us) without changing
signals or index. Fresh/reset fence checks and the full existing graphics and
pixel/readback fixture pass. Only client_probe and integer_vertex_probe native
targets are claimed built.

Game run-kmf_xwea reaches Horse Trials with the same 1280x720 FIFO/60 Hz,
optional GPU packed cache and 128 MiB texture-cache configuration as recent
comparisons. After a 45-second world warmup, the 45-second measurement sends
450 acknowledged pointer events at 10 Hz. Its 18 accepted complete timing
windows contain 540 frames in 41.535604 s: 13.001 FPS, 429.82 draws/frame.
Draw preparation is 32.12 ms/frame (packing 10.84, uniforms 10.97 nested inside),
GPU wait 16.66 ms, presentation 8.69 ms and retirement 4.68 ms. This single
regression window is not an off/on performance claim. Captures show the scene
and forward movement after a one-second W input; automatic release is
acknowledged. Temporary cache/profiling markers are removed afterwards.
The full observation, activity teardown and guest finalizers complete; emulator
exit is zero and both runner and isolated display cleanup complete.

Exact tested ELF SHA256:

- client_probe: 3ce9dbc1f35a7857498259eb0431fade207cb9ad11d9c94c97d9a0622e59f466
- integer_vertex_probe: e792219a727ac64b9a41fb81e56330f7fd5ad69ee0333ceede481b201e8171a4

Emulator: shadps4-buffer-fault-wide, SHA256
d2a7bafa7b34e9a21574d771a990b5c1d5382364b508a9809acbf22ef0b35476.
No physical PS4 test or new PKG. Standalone Orbis exposes no Cordial MCP
endpoint; the existing private file-control runner is used for game input and
captures. Private sessions, game files, logs and captures remain uncommitted.

Rollback: previous commit 30a0085 preserves the serial, texture-index-enabled
baseline. Revert this ownership change only with that serial frame path; it
must not become a fallback for a future overlapping pipeline.
