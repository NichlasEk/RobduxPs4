# Guarded asynchronous GL fences (2026-11-08)

The opt-in diagnostic attaches monotonic submission identities to GL sync
tokens. Completed tokens never wait for later recordings. Pending tokens keep
their semantics when the creation policy is switched off, and deleting a token
does not retire GPU resources. Zero-timeout/status queries may report pending;
finite waits distinguish already signalled, timeout and completion during wait.
The single-queue server wait conservatively blocks. Owner serial overflow
rejects submission before executing commands.

`/data/cordial-async-sync` enables this only with diagnostic dispatch and frame
profiling. Every diagnostic entry point except sync operations and GetError
first completes pending GPU work. This includes all 31 legacy/alias entry points
previously returned without diagnostic wrappers. If any raw procedure is ever
issued, creation is disabled for that process; a later raw lookup also completes
pending work before returning a pointer. No opaque unguarded pointer is assumed
safe. Generated legacy prototypes come from our own PS4GL header, not client
code. Entry-point guards remain in the diagnostic wrappers when mode is off.

Mapped writes use separate CPU staging; the pending GPU uses immutable uploaded
snapshots. Explicit flush/unmap, resource mutation/deletion and further drawing
all pass the conservative guard before affecting GPU-referenced resources.
Direct internal PS4GL callers still have the pending-submission ownership
contract; this experiment is not a general asynchronous public backend.

FRAME_TIMING adds async_sync and cumulative async_fences/async_guards. The guard
runs inside the entry-point timing interval, so moving the wait from FenceSync
to a guarded UseProgram would move attribution from api_sync to api_other;
waiting instead at swap moves it outside GL into present. A smaller sync
number alone is not a speedup. Presentation and command-buffer reuse still wait.
No multi-frame command/resource overlap has been implemented.

Host tests inject exact GL timeout/status/failure responses, mode-off behaviour,
old/new token identity, deletion, failed insertion and serial overflow. All 91
host tests pass. Native Vulkan runs run-atev39sv and run-wsyerp29 pass the full
fixture, including actual GPU pixels, old-token waits while new work is pending,
query output canaries on failure, pending token deletion followed by guarded
buffer deletion, and server wait. Both modes retain existing synchronous tests.
The native fixture enables the internal flag explicitly; the game measurement
separately checks marker/dispatch eligibility and reports its selected policy.

The standalone Orbis client has no Cordial MCP endpoint. Existing private file
controls supply input and captures; private session contents are not inspected.
No Roblox code changes, package replacement or physical PS4 result.

Client ELF SHA-256:
`25781391058d2107808c69b74df3e9a6d073c17d7f8176d7353657e1b9071963`.
Native fixture ELF SHA-256:
`676166acaa87be1a51d56e28b74f64c4b694caa64160ca33f50463ea6d7dbfef`.

The first game run, run-7g8b7seq, activates the marker with raw_issued=0 but
its observation limit interrupts the short repeat series. Its partial pair is
excluded from final performance conclusions. It exits zero with normal teardown;
all added markers are removed. Raw partial windows are retained separately as
build/async-sync-incomplete-{off1,on1}.json. A fresh run supplies a longer off/on/off comparison; its final on window
also hits the observation deadline and is excluded. Windows from different
processes are not pooled.

The second game run requests four 25-second windows after separate join/world
warmups, in run-bgv1va5p. Three complete (250 pointer events each, 10 Hz);
the final on window is interrupted. Its two complete 30-frame log records
are retained but excluded from the table and FPS conclusions. Texture budget
128 MiB, GPU packed cache, transient uploads and uniform-detail timing stay
constant. Full non-readback windows with matching policy are accepted; partial
transition records and errors are excluded. No build, native test, screenshot
or trace rearm overlaps the accepted windows. Other host workload remains
uncontrolled. These shorter intervals constrain small FPS conclusions.

| Mode | Frames | FPS | Sync API ms/frame | Present ms/frame | Fence wait ms/frame | Async fences/frame | Guards/frame |
|---|---:|---:|---:|---:|---:|---:|---:|
| off1 | 240 | 11.483 | 17.119 | 12.160 | 16.953 | 0.0 | 0.0 |
| on1 | 240 | 11.419 | 0.162 | 28.639 | 16.858 | 1.0 | 0.0 |
| off2 | 240 | 11.410 | 16.567 | 12.256 | 16.401 | 0.0 | 0.0 |

The on window creates one asynchronous fence/frame and triggers zero API
resource guards/frame. The wait instead occurs at presentation. Total fence
wait stays about 16–17 ms/frame; no useful CPU/GPU overlap or FPS gain is
established. The prior short pair independently shows the same attribution
shift (sync 15.587→0.162 ms, present 12.579→29.514 ms), but is not pooled into
a benchmark. The final on repeat is incomplete, so this is not a completed
two-pair FPS experiment. Keep the creation policy off by default.

This result points to frame/presentation ownership, rather than broader
resource-guard exemptions, as the next overlap boundary: no guard fired in
the accepted on window. Allowing CPU preparation of another frame would need
separate command/resource ownership and a compatible presentation completion
path. The measured waiting is not a promise of an equivalent FPS saving.

The stationary world capture was inspected. Attempts to capture movement after
the final series hit the normal deadline; no successful async-on world-movement
check is claimed. Native GPU pixel tests and progressing game frames are the
validation evidence for this candidate. Both game runs finish observation,
activity teardown and guest finalizers normally; exits and isolated-display
cleanup are checked separately below. All added diagnostic/cache markers are
removed. No new PKG.

Local evidence: build/async-sync-{off1,on1,off2}.json,
build/async-sync-summary.json, build/analyse-async-sync.py,
build/async-sync-incomplete-{off1,on1}.json, and the two game run directories.
