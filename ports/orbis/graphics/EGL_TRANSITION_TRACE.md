# Home-to-experience EGL lifecycle investigation (2026-10-30)

The standalone Orbis client has no Cordial MCP endpoint. The existing runner,
private saved session and native pointer controller were used. No compositor
input, client patches, injected code or session-content inspection was used.

`--client-gl-diagnostic` now enables bounded EGL lifecycle tracing. It records
return value, existing thread-local EGL error (without consuming it), owner
status, current opaque context/surface handles and caller address. Only the
owner's mutable backend state is read. It preserves native errno and guest errno
when that provider is linked. At most4096 records plus an explicit limit marker.
Successful calls can retain a prior EGL error; the recorded error is a snapshot,
not automatically the result of that call. Queries/swaps are not fully traced.

## Evidence

The old saved worker core confirms a null base pointer at the fault, with the
same PC/read address already recorded. The Android library's unwind information
restores the worker stack, but no exported symbol identifies the missing object.
Do not assign a speculative class name or infer a TLS/allocator defect from it.

`run-tnpqvf6j`: saved-session Home, click Steal An Egg. Before any traced EGL
replacement, a different emulator assertion occurs: `mprotect` permission denied.
Symbolic core stack: PageManager::UpdatePageWatchers<false,false>,
BufferCache::InvalidateMemory, Rasterizer::UnmapMemory, MemoryManager::UnmapMemory,
then posix_munmap. The logged watch range is not fully GPU mapped.
See ../emulator/GPU_WATCH_RANGES.md for the separate experiment.

`run-qcfqh2h3`: saved-session Home -> populated details -> Play. Events5-13 show
successful unbind, context deletion, surface deletion, termination, display
acquisition, initialization, context creation, surface creation and binding.
All report ownership and EGL_SUCCESS. Handles change from10001/10002 to10003/10004.
The old worker fault follows: PC0x20371e503 reading0x11600. There was one experience
start notification; the loaded notification already existed on Home. No game
world or physical console success was established.

This argues against a rejected EGL ownership/context transition as the immediate
cause of that worker crash. It does not establish correctness of every GL call,
resource lifetime or later drawing operation. Next: correlate the worker task
with engine/application boundary callbacks during datamodel replacement, without
inventing a missing object or masking errors.

## Validation

Native egl_probe `run-gcc7j2o9` passes with tracing active: wrong-thread rejection,
isolated/consumed error state, explicit owner handoff, deferred destruction,
context recreation and two GPU presentations. Existing host tests were not
rerun for these native-only graphics changes. No prior test counts are claimed
as a new run.
