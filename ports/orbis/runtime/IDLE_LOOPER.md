# Idle zero-timeout looper relief

The Orbis client now uses desktop Cordial's idle-spin policy: after 120
presentations, 64 consecutive empty zero-timeout polls permit a 250 us sleep
before the next real poll. An event, wake, error or nonzero timeout resets the
streak. No descriptor readiness is cached. A wake arriving during that short
sleep is handled by the subsequent real poll; this adds bounded requested
sleep latency, not a real-time latency guarantee from the host scheduler.

The client enables the gate at its one-second heartbeat and disables it during
teardown. The looper provider defaults to disabled. Create the private data
marker `/data/cordial-looper-spin` to restore continuous polling, or remove it
to enable the gate again. Changes take effect on the next heartbeat. The
`LOOPER` metadata now includes `idle_sleeps`; no event payloads are recorded.

## Why this followed the memory investigation

With the no-copy emulator interval traversal, run-pwn20v0o still showed upload
reuse slower than transient pages. Four 30-second phases with 10 Hz input gave:

| Policy | Full-window presentations/s | Pack ms/frame | Whole-phase page faults |
|---|---:|---:|---:|
| Transient 1 | 5.134 | 21.95 | 3,400,827 |
| Reuse 1 | 3.754 | 89.37 | 2,638,844 |
| Transient 2 | 4.930 | 22.76 | 3,167,422 |
| Reuse 2 | 4.303 | 79.53 | 2,589,860 |

These are changing live game workloads, not a deterministic replay. The page
fault counts include more than write-watch faults and cover complete phases,
whereas frame timing discards the first partial/readback windows. A 10-second
page-fault sample overlapped transient 2, so it is not an unprofiled control.
The 1,067 samples had no losses; 95.4% fell on store instructions in the
linked open-source libc's memcpy/memset. Addresses were resolved against the
own guest ELF after subtracting its 0x400000 load base, not against Roblox.
This locates writes, but does not separate first-touch from protection faults.

An attempted strace attach was denied by ptrace policy. Its empty logs are
**not** zero mprotect counts. No syscall-duration claim is made. Permissions
were not changed. Reuse remains opt-in; GPU readback and memory protection
semantics are unchanged by the looper work.

Separate 15-second CPU samples had no lost samples. A 2,339-sample stack
profile attributed 32.92% inclusive to emulator posix_poll (22.62% to its host
poll subtree); this is sampled user-space CPU, not frame wall time or kernel
cost. Looper logs independently showed approximately ten million empty polls
per ten seconds, with no callbacks, one registration and timeout zero.
Desktop Cordial already handles this pattern in
`crates/cordial-runtime/src/android/looper.rs`. Its 120-presentation startup
gate is retained here rather than applying a delay during early bootstrap.

## Verification

The extended looper probe checks disabled/default behaviour, the exact 64-call
threshold, wake reset, nonzero-timeout exclusion, runtime disable and errno
preservation across four thread lifecycles. Existing guest tests cover FD
callbacks, pending events, recursive polling, HUP/NVAL and descriptor cleanup.
87 host tests pass; native run-erbzvoqb passes with cleanup complete.
Release build and 1,885 Rust tests pass (38 ignored).

Client run-8riw_mkf completed observation, finalizers and cleanup; its late
measurement attempt hit normal run expiry and is excluded from FPS results.
Its steady enabled loop intervals were approximately 3,030–3,050 polls/s.
The standalone Orbis probe has no Cordial MCP socket, so these runs use
run-emulator.py and control-client.py. Raw profiles, captures, logs, assets and
session state remain local. No physical PS4 evidence is claimed.

## Same-process enabled/disabled comparison

Run-ftxal961, Steal a Wild Horse, transient uploads throughout. Each phase
lasted 45 seconds with 450 pointer moves (10 Hz). Timing excludes first partial
and capture windows. Task-clock covers the whole phase. No captures or Vulkan
validation ran inside these windows.

| Phase | Frames | Presentations/s | Process CPU cores | Draws/frame |
|---|---:|---:|---:|---:|
| Enabled 1 | 180 | 4.398 | 1.377 | 340.04 |
| Disabled 1 | 180 | 4.647 | 2.309 | 340.53 |
| Enabled 2 | 180 | 4.596 | 1.334 | 339.14 |
| Disabled 2 | 150 | 4.697 | 2.280 | 338.98 |
| Disabled 3 | 180 | 4.716 | 2.300 | 347.42 |
| Enabled 3 | 180 | 4.800 | 1.342 | 342.11 |

The repeatable result is approximately 0.94–0.96 CPU cores recovered, about
40–42% of this emulator process's measured CPU consumption. There is no stable
FPS improvement: the first two enabled phases were slower and the last was
faster. This is an online changing scene, not a deterministic performance or
input-latency qualification. Enabled looper rates remain around 3,000/s;
disabled rates return to roughly one million/s in the same process.

The final fresh capture shows the world, animated horse and readable UI, but
the local avatar is absent in this run. Missing-avatar startup was also recorded
before this change in UPLOAD_PERFORMANCE.md, but its cause is not established
and this comparison does not prove the new gate cannot affect startup. Do not
claim complete visual correctness or playability. The final control marker is
removed, restoring the enabled post-startup policy. Earlier command-pool
teardown diagnostics are not resolved by this change.

Local evidence: build/idle-backoff-summary.json, idle-backoff-repeat-*.json,
*-perf.txt, idle-backoff-repeat-after.png and the run's LOOPER/FRAME_TIMING logs.

Run-ftxal961 completed the 600-second observation and guest finalizers, emulator
exit 0, cleanup complete. The 480-second run-8riw_mkf also completed guest
finalizers; runner cleanup then terminated the emulator with -15. Neither run
requires a retry to finish cleanup.
