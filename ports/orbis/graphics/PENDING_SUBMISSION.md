# Pending submission ownership (2026-11-08)

The frame owner can now enqueue without immediately waiting. This is an internal
foundation for testing CPU/GPU overlap, not an enabled Roblox optimisation.
The public GL fence implementation still waits and publishes completed tokens.

State 3 means submitted but completion not yet observed. The owner retains the
command buffer, fence, context and snapshots. SubmitPending is idempotent while
pending or already complete. The older synchronous Submit API retains its
explicit completed-recording replay behaviour. Wait returns VK_TIMEOUT without
poisoning or releasing the owner; genuine errors poison it. Completion updates
queries exactly once. Resume and presentation wait before resetting, releasing
or presenting. Quiesce requires successful device-idle before cleanup, including
recovery after a prior wait error. Failed device-idle retains resources.

The internal bridge probe entry points are not registered as GLES procedures.
Their caller must not mutate/delete resources while pending; this change does
not add resource versioning or multiple in-flight frames. Bridge readbacks,
Finish/deactivation and capture recognise pending work. Direct raw PS4GL calls
are not a safe general interface for resource mutation during this experiment.

A deterministic host test links the actual frame-owner implementation to mock
Vulkan completion/failure responses. It verifies zero initial waits, timeout
retention, idempotent pending submission, legacy replay, completion callbacks,
wait-before-reset/present, no release on failure and device-idle recovery.
All 90 host tests pass. Native pixel checks separately exercise explicit poll/
wait, bridge readback, presentation and recording resume after pending enqueue.
The deterministic mock is what guarantees coverage of timeout/failure states;
a real GPU may already have completed when polled.

The previous bounded Horse Trials trace contains ClientWaitSync/DeleteSync/
FenceSync followed by UseProgram/BindBuffer/UnmapBuffer and subsequent draws.
Thus enabling asynchronous GL fence creation requires auditing resource
mutation and assigning stable submission identities to GL tokens. The observed
16.5–16.9 ms sync wall time is real GPU waiting, not proven removable overhead.
No FPS improvement or physical-console result is claimed here.

The native candidate is built with the same client GL behaviour. First native
Vulkan run-9z91m55l passes and its zero-timeout probe reports pending (1) with
two retained snapshots, then completes and validates GPU pixels. The synchronous
GL fence/Finish/Flush regression cases also pass. The standalone Orbis probe
has no Cordial MCP endpoint; existing private file controls are used for the
separate client regression, without reading private session material.

Initial candidate client ELF SHA-256 (the game regression below):
`c6b07b2385404a05aaedaac70fe2d5e1dd87a6c7bb44bc046ac46bdceb24b8e4`.
Initial native fixture ELF SHA-256 (first two runs):
`1de6f0c9c10dd4a5d12374c71f0fea096e831363ac5b6cdd341a474c7f992797`.
Only the client/integer native build targets are claimed passing; the older
gl_probe/egl_probe all-target linkage limitation is not addressed here.

Repeat native Vulkan run-28phjq4_ also passes, again observing a pending
zero-timeout result with two retained snapshots. Both emulator exits are zero
and both isolated display wrappers report complete cleanup. Native logs are
build/pending-submit-native.log and build/pending-submit-repeat.log; the
90-test host summary is build/pending-submit-host-tests.log.

Next gate: connect GL tokens to submission identities and audit mutation/
deletion while work is pending. Only after that can a same-process on/off
Roblox experiment measure whether useful CPU/GPU overlap actually occurs.
The present owner still holds only one command buffer, and presentation/reuse
still wait for it, so multiple-frame overlap is not implemented.

Final review added a context-identity guard before waiting in FrameBegin.
A deterministic regression switches to a different context with the same
device/pass and verifies rejection without any wait, callback or retirement.
The focused host test passes after this change. The live game run-tpwsg8hg
uses the initial candidate above, before this additional wrong-context guard;
its ordinary single-context rendering/movement was inspected. No performance
comparison is inferred from this functional run or its warmup input windows.

Final client ELF SHA-256:
`a631a9ec34e96ff709688ed28c5a3e6fc6ad73059df2ec4b724943a33dd0bd49`.
Final native fixture ELF SHA-256:
`2eaf797e18b8bf81dc5c646cadc190ad59f6e8a48d0bc5ddcf41a54e7e38c192`.

Final native Vulkan run-xuaatpz5 passes with the context guard included.
Game run-tpwsg8hg finishes observation, activity teardown and guest finalizers.
Both emulator exits are zero and their isolated display wrappers clean up.
No diagnostic/cache policy markers were added to this game run.

Follow-up: [guarded asynchronous GL tokens and game comparison](ASYNC_SYNC.md).
The default remains synchronous; the explicit diagnostic now exercises the
GL-token connection built on this ownership layer.
