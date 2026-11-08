# Texture transitions in their owning draw recording

The opt-in `cordial-texture-owned-transitions` marker moves immutable texture
layout transitions into the frame's command buffer. It is read by the profiling
bridge between frames; removing it restores the existing synchronous uploader.
The default remains off. This does not enable two-slot scheduling in Roblox.

Previously every new sampled image submitted a separate command buffer and
waited for its fence on the rendering queue. During two-slot scheduling that
wait would drain the preceding frame while the CPU prepares the next one.
The owned path removes this submission/wait for ordinary managed draws.

Texture constructors prepare image/memory/view/sampler and store the pending
mip count in the snapshot, without recording any command. Only after all of the
draw's texture preparation succeeds does uniform upload commit the barriers.
A later texture-preparation failure therefore uses the existing cleanup safely:
there is no recorded reference to any of that draw's newly created images.
After commit, the snapshot stays in the frame's recording until retirement.
No fallible operation occurs between the first barrier and restoring the pass.

For a live pass, commit ends and resumes the same render pass/framebuffer and
extent with the existing LOAD/STORE attachment semantics. It preserves target,
depth and attachment pins, target revision, dynamic state and buffer bindings.
An attachment memory dependency preserves prior color/depth/stencil writes.
Each new owned image transitions PREINITIALIZED -> GENERAL with HOST_WRITE ->
SHADER_READ dependency. A duplicate borrowed snapshot never repeats its owner's
barrier. Already cached images need no transition. Commit clears pending levels.

Active queries, unmanaged command buffers and incomplete pass identity keep the
synchronous uploader. That fallback may still serialize an overlapping queue;
the bridge integration must account for it. This implementation covers the
current fragment texture path and retains its existing stage masks.

## Verification

102 host tests pass. The new production-header test checks delayed preparation,
abort before commit, two images including a duplicate borrow, exact pass resume,
no-pass commit, idempotence, and active-query/disabled fallback selection. The
owned path rejects any separate uploader submission/wait in this test. It also
passes ASan/UBSan. Cargo release build and workspace tests pass. The host abort test models cleanup of an unrecorded snapshot;
it does not inject every allocation failure into the complete native draw path.

Native initial run-kljouw0f passes the full fixture and exercises 200 owned
barriers. Final run-h4a78208 additionally covers 3D/cube draws and two independent
frame owners, each with a newly created sampled image. Both native images read
back red/blue correctly and retire independently; the probe verifies at least
two owned barriers. The later fixture section reports 201 owned barriers and
checks sampler/mip readbacks, buffers and immutable snapshots. The serial
transient uploader is tested again with the option off. Vulkan validation was
enabled; final guest pass, exit zero and runner/display cleanup are confirmed.
These are emulator results, not physical PS4 evidence.

Tested ELF SHA-256:
- client_probe: `049974d82635d37b60a35686d4a9740d20cabd32e02f6edee77897646ce2fbc9`
- integer_vertex_probe: `51c5cf05eeb908e60bbc132813c704bc8bee8809502826dd04520e4435d6a210`

The standalone Orbis probe has no Cordial MCP endpoint. The established private
file-control harness supplies game input and captures; raw data stays local.

## Horse Trials off/on control

Run-uvv2xqud uses four 45-second measurement windows, each after 15 seconds of
warming, with 10 Hz pointer input throughout and first partial timing rows
excluded. Packed GPU cache, 128 MiB texture cache and sampler variants are on;
volume slice-major remains default-on. No capture occurs in a measured window.

| Window | Owned barriers | Frames | FPS | Draws/frame | Texture wait ms/frame |
| --- | --- | ---: | ---: | ---: | ---: |
| 0 | off | 600 | 14.095 | 425.095 | 0.1162 |
| 1 | on | 630 | 14.560 | 423.956 | 0 |
| 2 | off | 630 | 14.248 | 426.302 | 0.1154 |
| 3 | on | 600 | 14.348 | 423.885 | 0 |

The cumulative owned-barrier counter advances by exactly one per frame in both
on windows and zero in both off windows. Texture builds remain approximately
one per frame, with no evictions or budget/slot rejects. FPS pairs improve by
3.30% and 0.71%; aggregate rates are 14.173 off / 14.456 on (+2.00%). Draw counts
vary slightly; this small variable gain is not a prediction for a pipelined game
or physical hardware. The reliable mechanism result is removal of the uploader
queue wait. Keep the option off by default until the frame scheduler integrates it.

Rendering and W-key movement pass with automatic release acknowledged. All five
measurement/policy markers are removed after the final on-window capture and
movement check. The full 600-second observation, activity teardown and finalizers
complete with guest pass, exit zero and runner/display cleanup. Raw evidence is local in `build/owned-transition-*-measure.json`,
`build/owned-transition-series.log` and `build/frame-split-owned-transition-*.png`.

## Remaining pipeline work

Roblox still uses the serial frame bridge. Two owners now have independent
completion packets and native textured draw evidence, but the bridge must
alternate slots, enqueue before presenting the older image, preserve global
sync ordering/presentation counters, and drain both slots for synchronous reads
and teardown. Close profile windows at submission rather than retirement. The
30 FPS acceptance gate still needs repeated warmed game controls after those
changes, and further CPU preparation reductions may remain necessary.
