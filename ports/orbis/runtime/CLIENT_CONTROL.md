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
