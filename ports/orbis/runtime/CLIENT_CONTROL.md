# Standalone Orbis client diagnostics

The standalone Orbis probe has no Cordial MCP endpoint. These opt-in commands
use our existing platform pointer boundary and GPU frame readback, not engine
introspection or compositor input. Account state stays in the private session
store. Screenshots and client logs stay in ignored build directories.

Add --client-control to run-emulator.py with --client-activity and the existing
client assets/session options. Omit --client-pad and --client-input-click-test;
the runner rejects competing input owners. Frame requests require the existing
--client-gl-diagnostic option. The observation timeout still bounds the run.

From the checkout root:

    python3 ports/orbis/control-client.py build/orbis-loader/emulator-runs/RUN --capture
    python3 ports/orbis/control-client.py build/orbis-loader/emulator-runs/RUN --click 230 480

The helper validates1280x720 coordinates and waits for each move/press/release
command to be consumed. Consumption proves dispatch, not a successful UI action.
Capture waits for a freshly published cordial-frame-latest.ppm; the render thread
writes a temporary file and renames after complete GPU readback. A timeout is an
error, never permission to treat an old frame as current. Only fixed filenames
and numeric pointer events are accepted; there is no command execution protocol.
Do not run two controllers against the same probe.

## 2026-10-29 evidence

- run-7k6a_ove: saved login reaches Home; fresh GPU capture shows populated Home.
  Click230,480 opens My Small Business details and GPU capture shows Play.
  Worker crashes before the subsequent Play command is consumed.
- run-bnxscjc6: same saved session, same details click; shorter delay then
  click580,255. All six pointer events consumed, fresh GPU capture shows pointer
  over Play while details still load. Same worker crash follows. No observed
  gameActivity_onExperienceStart or game-join confirmation in this run.
- Both: PC0x20371e503 reads0x11600. This is the pre-existing worker fault, not
  proven game loading. The first run's late programs77/78 (previous mip-bias
  failures) link successfully. Do not attribute the crash to those old failures.
- Native client build passes; helper/runner Python compile; invalid coordinate
  and conflicting control/pad CLI rejected. Earlier session change passed all84
  host tests. Actual click/capture exercised in both native emulator runs above.

These results establish reproducible details-page crashes and autonomous test
input, not playable gameplay or physical PS4 success. Remaining JNI gaps include
LocalStorageManager.getAllocatableBytes and Android SharedPreferences; their
causal connection to the worker crash has not been established.

## Worker-fault controls

The allocator boundary logs Android ENOSYS(38) consistently; the engine's
fallocate error text varies because it appears to log errno rather than the
POSIX function's direct return. That logging explanation is inferred, not
client-code analysis. Do not change the adapter to manufacture success or clobber
errno: the tested POSIX contract requires preserving it.

run-5c9txat2 set FFlagLoadUncompressedRbxmCache=False; run-_rv3zcej also set
FFlagLoadUncompressedRbxmCacheForOta=False. Both reached My Small Business's
details then reproduced PC0x20371e503/read0x11600. Cache-write errors remained.
These controls do not establish that all caching was disabled or exonerate the
storage boundary; they establish that these two settings did not fix the fault.

Temporary diagnostic runs queried nativeGetFFlag(String,boolean), whose descriptor was
verified from the APK's Java declarations with tools/dex_method.py. The meaning of its boolean parameter has NOT been established. run-95_764_4
returned false for both parameter values with experimental settings, but normal
settings in run-pb61iyai returned the same results. This is NOT verified override
readback; earlier interpretation as opposite defaults was withdrawn. The inconclusive flag-query instrumentation was removed after this comparison.
Normal launch settings remain untouched; the experimental documents are ignored.

NativeHelper.gameActivity_onExperienceStart()V now records a notification count,
separately from onGameLoaded(J)V. The main loop reports changed counts, never
claims gameplay from either. The host JNI test exercises the exact descriptor.

run-pb61iyai used normal settings and clicked Steal An Egg instead. It failed on
the render thread at PC0, not the Worker B/0x11600 fault. Private core symbolic
unwind (no client disassembly) and SysV argument registers match a383x216 colour
GL_NEAREST blit. Its lookup log reports both glBlitFramebuffer and EXT missing;
the preceding GL bind rejects READ/DRAW_FRAMEBUFFER. This is strong evidence for
a missing blit entrypoint, to be checked by native pixel tests and client retry.
The callback counter reported start=0,loaded=1 already on Home: onGameLoaded is
also used for the app shell and cannot independently prove a joined game.

The controller also accepts --wheel X Y STEPS (bounded -20..20) via the documented
nativePassMouseWheel(FFF)V JNI export; its descriptor was checked against this
APK. Commands still target only the probe, never the compositor. Negative steps
scroll down. Observe a fresh frame to confirm the UI effect.

run-6nhm73df verifies native wheel navigation: --wheel1000 600 -6 revealed the
recommendation row. Click230,205 opened Steal An Egg; a fresh GPU frame showed
its fully populated details. Click580,255 was consumed and produced
EXPERIENCE start_notifications=1 loaded_notifications=1 (loaded was already1
on Home), then Worker B hit PC0x20371e503/read0x11600. This is a verified start
attempt, not a new loaded event or playable world. No blit transfer was recorded
in this run, so it does not itself prove the former PC0 path was traversed.
