# Per-recording packed-vertex cache pins

2026-11-08. GPU packed-cache slots now count recording owners instead of a
single global used flag. Each recording carries a 512-bit set of its pins in
PS4GLRecordingResources. Repeated bindings within one recording acquire only
one reference; another recording acquires its own reference. Submission moves
the pin set with the resource bundle and clears the source.

Completion releases only that recording's references and clears its set. A
duplicate completion does not release another recording's reference. Existing
invalidation, recycle and eviction paths continue to require zero references
before overwriting or freeing a slot. The 64 MiB budget is unchanged, and cache
disable can reclaim completed entries while referenced entries remain intact.
A bundle containing only pins is also an occupied transfer destination.

The existing serial completion gate still controls production retirement. The
cache helper supports separate owners, but the renderer does not yet overlap
frames. Texture-cache borrowing, query state, targets and queue/presentation
resources remain separate prerequisites. This change does not establish an FPS
gain or meet the 30 FPS acceptance gate.

## Tests

95 host tests pass. packed_recording_test executes the actual cache binding,
invalidation, retirement, allocation-selection and recycle code; only Vulkan
allocation/mapping/binding is simulated. It covers repeated-bind deduplication,
two owners completing in both orders, repeated completion, pin-only transfer
rejection, all 512 slots and bitset boundaries, invalidation and budget pressure
while either owner remains, byte preservation until the last completion,
subsequent recycle, and cache-disable cleanup. The real frame-owner test also
checks that the high-word pin survives submit, timeout and restore.

Both host tests pass ASan/UBSan with leak checking. The native fixture now
checks pins before and after repeated cached draws, follows them into the
submitted owner after readback, and verifies release after presentation. Its
existing GPU pixel/mutation/recycle/pressure fixtures exercise actual storage.

Native run-uf2oopzt passes the pin assertions and complete graphics fixture
with Vulkan validation, emulator exit zero and runner/display cleanup.
Exact ELF SHA256:

- client_probe: 8d5bc6f6281fc2c5c06c175a6fead5d436b628bd563521eb607d1d760646ecd8
- integer_vertex_probe: 3565d7c81036ab7cc7477ddc1eb951738adec3641824be043da85a0b53748090

The first game attempt, run-e5fzza1e, exits with guest status 1000 (process 232)
after BEGIN client diagnostic and before the relocation/constructors-returned
marker, JNI_OnLoad or activity rendering. Logs were inspected before retry;
no cache-frame result exists for that attempt. Runner and display cleanup finish,
but observation, teardown and guest finalizers do not. The cause is unresolved;
this is not performance evidence. A fresh isolated run uses the identical ELF.
Retry run-wf6bjonq reaches Horse Trials. At 1280x720 FIFO/60 Hz with optional
GPU packed cache and 128 MiB textures, a 45-second world warmup precedes a
45-second window with 450 pointer inputs at 10 Hz. Its 20 complete accepted
intervals contain 600 frames in 42.351241 s: 14.167 FPS, 425.91 draws/frame.
Draw preparation is 29.30 ms/frame (packing 8.56 and uniforms 10.86 nested),
GPU wait 15.72 ms, queue presentation 8.36 ms and retirement 4.51 ms.
Captures verify rendering and forward movement after a one-second W input;
automatic release is acknowledged. The post-window captures also show the
game's slow-connection warning, absent from the warmup capture. This single
regression window is not a controlled performance gain, stable-network proof,
or 30 FPS acceptance. Temporary markers are removed after movement. Full
observation, activity teardown and guest finalizers complete; emulator exit zero
and runner/display cleanup complete.

Only client_probe and integer_vertex_probe native targets are claimed built.
The donor and emulator are unchanged. Standalone Orbis has no Cordial MCP
endpoint; game input/captures use the existing private file-control runner.
Private sessions, assets and raw evidence remain local and ignored.

Rollback: a1d5eb7 contains the preceding serial recording-owner implementation.
Do not revert to its global used reset after enabling overlapping recordings.
No physical PS4 test or new PKG.
