# Continue a recording before exhausting upload payload

The real client run-tz3994qk failed at glDrawElements after respawning:
1483 snapshots,259083632 bytes of payload,171180032 reserved upload bytes,
148 pages. The rejected texture/uniform upload crossed PS4GL_UPLOAD_BUDGET
(256MiB). CPU texture storage was not the rejecting limit.

The draw path now preflights its vertex/index bytes and the same texture and
uniform calculation used by the actual uploader. Before uploading or binding
any inputs of this draw, it can submit and wait for earlier draws through the
existing frame owner. FrameBegin resets the completed command buffer before
retiring snapshots, retains the acquired image and resumes with LOAD semantics.
The target and pipeline are prepared again. Texture reuse is recalculated after
retirement; the complete current draw is then uploaded into the new recording.
No GL error is cleared and no extra presentation is issued.

Budgets are unchanged. A single draw exceeding the entire payload budget still
fails. Missing submission ownership or an active occlusion query prevents this
automatic boundary rather than silently truncating a query. Query segmentation,
reserved-page exhaustion and driver allocation failures are not handled by this
payload fix. The existing Finish/Flush continuation tests remain in the native suite. Donor sources, client code and emulator are unchanged.

## Regression evidence

The new native test creates a2048x2048 RGBA texture and18 distinct revisions.
It samples one defined texel from each revision into a separate target stripe,
forcing288MiB of actual texture snapshots without an intervening presentation.
It reads all target pixels, rejects farther fragments with retained depth and
admits nearer fragments only where retained stencil was written. It verifies
at least one automatic continuation and exactly one explicit presentation.

Old draw path with the same test: run-sni7ju99 fails at the original
texture/uniform budget, payload251662464 and31 snapshots. Fixed path:
run-i4nf_z0e passes the new288MiB test and the full native graphics suite with
Vulkan validation; cleanup complete. Earlier fixture attempts using texelFetch
failed shader import before reaching the memory test and are not budget controls.
The final fixture uses the already supported normalised texture sampling path.

Standalone Orbis has no Cordial MCP endpoint; real-client checks use the existing
private control-client.py boundary. Local screenshots/session state remain
ignored and are not committed. This is emulator evidence, not physical PS4 proof.


Real replay run-fdotllk9 completes600s, exit0, cleanup complete, no VUID,
RBXCRASH or allocation rejection. It enters the world and accepts UI Respawn,
but presentations stop at646 afterwards while the main loop keeps polling.
A new capture times out and is not treated as evidence. No automatic upload
continuation was logged in this particular replay; runtime reproduction of the
old memory failure is intermittent. The deterministic native regression, not
this replay, proves the corrected budget path.

A10s CPU sample during the stall has3256 samples:20.36% in the owned
mutex.cpp registry Guard,4.48% in its TLS find_key traversal. These are sample
shares, not elapsed-time/FPS claims, and do not prove the lock causes the stall.
The separate startup-input diagnostic remains off; respawn-alone movement
could not be verified in this replay. Host86/86 tests pass.
