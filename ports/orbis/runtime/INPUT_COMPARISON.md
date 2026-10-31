# Linux / Orbis first-spawn comparison (2026-10-31)

## Shared client and limits

Both use the local candidate-0.apk and libroblox.so under build/roblox-input.
SHA256 APK:86eb9e513c01b0d9f2b5658b390e53b9b9fb192aae307d91dd4792a57bc0e2f1.
SHA256 library:4892d8949918db453f72d3db64093bc985f3ed6dba870a6381d9f3be3b7a3338.
The artifacts, profiles, account data and screenshots remain local/ignored.
Linux uses target/release/cordial-run with --host-libc --game-activity and the
existing separate orbis-join-control profile. --host-libc is a diagnostic ABI
compromise. This is not proof that the plain Linux loader works.

Linux uses Vulkan/NVIDIA4090 on an isolated headless sway Xwayland display,
with input/capture through tools/cordial-mcp.py (no compositor injection).
The initial Xvfb attempt stopped at2 presentations; a move did not revive it,
and MCP backtrace could not attach (ptrace denied). No global permission
changes were made. Xwayland worked and restored Home. The first wrong-root
launch was stopped; no existing profile was copied or altered to recover it.

## Zoo Tycoon

Startup hover seeding OFF in both paths. Linux was started with
CORDIAL_NO_GAME_SEED=1 and gameseed off confirmed through MCP. It was resized
to1280x720 before the W test; Orbis is1280x720. Linux held-key keepalive remains
its normal implementation; prior Orbis on/off keepalive controls did not move
the character (GAMEPLAY_KEYS.md). Therefore this is not byte-for-byte input
stream equivalence. These are different server sessions, not matched physics
or performance benchmarks.

Linux first join: visible avatar; W held2s did not visibly displace it against
the entrance. Fresh compare-linux-zoo-before.png and compare-linux-zoo-w.png.
UI Respawn returned to the world; W held2s then moved through the entrance
onto the path. Fresh compare-linux-respawn-before.png and
compare-linux-respawn-w.png. All are under build/. The900s Linux observation
ended normally with exit0. A later leave request arrived after exit and was
refused by the stale socket; it is not a gameplay crash.

Orbis comparison: run-76xase85 likewise did not move at first spawn, then W/S
and D/A moved after UI Respawn. Later native runs with400 actual pointer moves
or105 early W pairs still failed first-spawn movement. See TLS_REGISTRY.md
and GAMEPLAY_KEYS.md. This symptom is reproduced on Linux with startup seeding
off; it cannot currently be attributed uniquely to an Orbis lifecycle defect.
This does NOT establish Linux behavior with its default startup seeding on.

Linux world signs, names and interaction text are legible; the corresponding
Orbis views show striped/missing text. This is separate native graphics work.

## Steal a Wild Horse, Linux control

Fresh Linux process, same profile and APK, startup seeding OFF,1280x720.
Joined through Home/Continue -> detail -> Play. Dismissed the Welcome Back
panel with Awesome and closed the leaderboard. No respawn. W held2s moved the
avatar from the crate/display area to the fence. Fresh local evidence:
build/compare-linux-horse-ready.png and compare-linux-horse-w.png.
The client was deliberately stopped after this measurement before starting
Orbis, so its termination is not a gameplay crash or a full600s stability run.
This differs from Zoo Tycoon under the same Linux seed-off policy; it does not
prove a universal first-spawn defect. The welcome-panel clicks and game-specific
spawn scripts differ, and their causal role is not established.


## Orbis horse and interactive handover

run-1vhr4l5j joined the horse game's 3D world with no join denial. The fresh
build/compare-orbis-horse-loading.png shows scene geometry, HUD and the purple
horse; world text/posters are striped/missing and the local avatar is absent in
that capture. The leaderboard was closed, but a W movement comparison was NOT
yet made when the user requested a visible window. The emulator was deliberately
stopped for handover; do not count that as a crash or movement failure.

The requested visible session is run-cfe6sck_, same client/native build, --visible
--client-pad,600s observation/720s host deadline, saved private session. It uses
pad-to-pointer controls and is not the direct-key diagnostic mode; do not confuse
WASD moving its pointer with game movement. No movement acceptance result has been supplied.
The temporary Linux clients and virtual comparison displays were stopped.


## Visible-session CPU sample and performance steering

The user explicitly reports poor performance independently of control problems.
A10s99Hz cycles:u perf sample during run-cfe6sck_ contains1653 samples,799 in
our native ELF. malloc179 (10.83%), __bin_chunk179 (10.83%), memset96 (5.81%),
registry Guard47 (2.84%), ps4glPackThin32:46 (2.78%), memcpy43 (2.60%).
Owned SDK allocator instruction inspection places several hot IPs immediately
after atomic exchange/locked-store sequences, alongside bin-list manipulation.
Sampling skid means this is NOT proof that the adjacent FWAIT instruction is
expensive. No proprietary client disassembly was used.

The DWARF callchain text contains954 empty blocks (including separators), so it cannot
reliably identify the guest allocator callers. Do not infer that graphics alone
causes the allocations, or that22% sample share is22% of frame wall time.
Private data: build/comparison-visible-perf.data and the corresponding sample/
stack text files. The visible process was215% CPU and about4.6GiB RSS at the
start of sampling; RSS includes emulator resources and is not live guest heap.

Linux's MCP reported median38-44FPS in inspected gameplay windows. This is an
informal observed gap, not matched-scene/frame-time benchmarking against Orbis.
Next isolate allocation rate/caller ownership and frame phase timing before
changing allocator/locking semantics or reducing rendering quality. Preserve
native heap correctness/reuse tests. User-visible controls and performance are
separate acceptance gates.

run-cfe6sck_ reached its600s deadline and exited normally. The requested visible
window was not closed early for profiling. No movement result is inferred from
pad-to-pointer input counts. Do not restart an identical test to call it faster.
