# GL API timing groups

The optional frame profiler partitions its existing inclusive GL interval into
`api_draw`, `api_buffer`, `api_uniform`, `api_texture`, `api_sync` and
`api_other`. The generator assigns one group per typed diagnostic entry point.
Draw means DrawArrays/DrawElements/DrawRangeElements, not DrawBuffers. Buffer
excludes framebuffer/renderbuffer and draw/read-buffer selection. Uniform means
uniform setters; queries fall into other. Texture includes texture/sampler
entry points. Sync includes finish, flush and sync-object entry points.

Both aggregate and group receive the identical elapsed value from the existing
two clock reads. Group totals partition the GL total; they must not be added
to it. Nested backend phases also overlap these intervals. These are inclusive
wall times, not CPU utilisation: glFlush currently calls the synchronous finish
path, and draw calls may also wait. No GPU work or synchronisation is removed.

`cordial-profile-no-api-time` continues to preserve aggregate and group call
counts while suppressing their clocks and times. Disabled profiling remains
inactive. There is no new user setting or change to rendering defaults.

A deterministic host fixture checks disabled, timed and count-only intervals,
exact partitioning, two clocks per API call, and independent detail gating.
All 89 Orbis host tests pass. The changed client_probe/integer_vertex_probe
targets build; native Vulkan run-cmb70dyt passes. An attempted all-target
Orbis build fails in gl_probe/egl_probe FSELF creation with unresolved
cordial_guest_errno; this is outside the modified timing paths and remains
unresolved, so this is not an all-target build success claim.

The standalone Orbis client has no Cordial MCP endpoint. Existing private
file-control tools supply input/capture; no new control harness is introduced.

Reproduce the aggregate check on locally retained accepted-window JSON:

```sh
python3 ports/orbis/graphics/analyse-api-groups.py build/api-groups-timed1.json build/api-groups-counted.json build/api-groups-timed2.json
```

The analyser rejects mixed policy windows and any mismatch in group time or
call-count sums. It excludes readback/error windows. A zero timed total in
count-only mode is unmeasured work, not eliminated work.

Candidate client ELF: build/orbis-loader-opt/linker/client_probe.elf, SHA-256
`dd84c7b79fe96ae9d4007385c7668d35a991d6df7e5c1182a0464c1783627e09`.
Emulator: the previous shadps4-buffer-fault-wide binary, batching/timing
environment controls unset. No proprietary binary changes or new PKG.

## Horse Trials results (2026-11-07)

Run-lipwiufb, 1280x720 at 60 Hz FIFO on the isolated NVIDIA display, transient
upload pages, texture budget 128 MiB, GPU packed cache on, UNORM8 default,
uniform detail on. Join/world warmups are excluded. Three 45-second windows
each receive 450 pointer events (~10 Hz); captures and tracing occur outside
these windows. Other host workloads remain uncontrolled.

| Window | Frames | FPS | Draw API ms/frame | Buffer API | Texture API | Sync API | Other API |
|---|---:|---:|---:|---:|---:|---:|---:|
| api-groups-timed1 | 480 | 11.935 | 31.201 | 4.527 | 0.305 | 16.899 | 9.833 |
| api-groups-counted | 480 | 11.980 | 0.000 | 0.000 | 0.000 | 0.000 | 0.000 |
| api-groups-timed2 | 540 | 12.040 | 31.129 | 4.522 | 0.302 | 16.463 | 9.747 |

Group time and count sums match the GL aggregate in every accepted record.
The count-only middle window has zero API times by design. Uniform setter
calls are zero in this scene; backend uniform preparation still costs time
inside draws. No new FPS improvement is claimed from this instrumentation.

The repeated breakdown identifies roughly 31 ms/frame in draw entry points,
16.5–16.9 ms in three sync entry points/frame, and 9.7–9.8 ms in about 16,500
other entry points/frame. Backend waits account for nearly all the sync group. This is time spent
waiting for real work, not 17 ms of proven removable overhead; the benefit
of overlapping that work with CPU preparation remains unmeasured.

After measurements, a separately rearmed bounded trace reaches its record
limit. It includes 64,677 glGetError calls and roughly 14,540 each of vertex
attribute enable/pointer/disable. These are partial-trace counts, not per-frame
rates or timings. The observed sync calls are six each of glFenceSync,
glClientWaitSync and glDeleteSync; there are no glFlush/glFinish entry calls
in that trace. Source inspection shows glFenceSync calls finish_current_commands
before publishing an already-completed token. This makes synchronous fence
creation the next concrete target; merely removing the wait would violate
fence and resource-lifetime guarantees. A future candidate needs genuine
pending fence ownership, zero-timeout/status tests and retirement validation.
The frequent diagnostic proc-name lookup is a secondary candidate; its
individual cost has not yet been isolated.

Fresh world and movement captures were inspected. A W press and automatic
release were acknowledged and the scene/avatar position advanced. Trace and
capture costs are excluded from the table. Raw local evidence is
build/api-groups-{timed1,counted,timed2}.json, build/api-groups-summary.json,
build/api-groups-call-counts.json and build/frame-split-api-groups-*.png.

Game observation and activity teardown complete, guest finalizers complete,
emulator exit zero and isolated display cleanup complete. All added policy
and trace-reset markers are removed. Physical PS4 validation remains pending.

Follow-up: [guarded asynchronous fence experiment](ASYNC_SYNC.md) separates
submission from completion and checks whether the sync cost is removed or
merely attributed to a later boundary.
