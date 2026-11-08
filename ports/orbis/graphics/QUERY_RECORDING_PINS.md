# Query ownership per recording

Each recording now carries a 128-slot query bitset. A query pool has exclusive
recording ownership: its existing recorded flag prevents another recording from
resetting/reusing it until retirement. This differs from shared immutable texture
borrows; two outstanding resets of one query pool would destroy its result.

The backend pins and marks the pool recorded before emitting reset, not after
a successful begin. If render-target preparation then fails, deletion defers
pool destruction until the recording is discarded. Allocation failure before
reset adds no pin. End commands require the active recording's pin. Explicit
backend destruction refuses recorded/pending pools.

Frame completion passes the submitted resource bundle to query resolution.
Only queries in that bundle can have availability/result/pending changed.
Retirement clears only its own bitset and query flags, destroying deleted pools
only after the command buffer has been reset/discarded. Completion alone retains
pins because the existing frame path can replay a completed recording. Resource
transfer rejects a destination containing query pins even if it has no snapshots.

Serial scheduling remains enabled. Active queries spanning frame boundaries,
program/pipeline mutations, synchronous readback, the donor queue epilogue and
presentation still need explicit guards/ownership before a second frame slot.
This is an overlap prerequisite, not a claimed performance improvement.

## Tests and limits

query_recording_test uses production GL query API/backend functions with mocked
Vulkan commands/results. It tests owners retiring in both orders, completion
isolation, delayed deletion, word boundaries, allocation/target failures,
pre-reset ownership, cross-recording end rejection, unavailable output and
32-bit result clamping. frame_submission_test checks the submitted query bundle
is passed to completion and retained through the existing owner lifecycle.

The native fixture checks query pin transfer at real submission and deletion
only after presentation. An initial fixture incorrectly assumed an empty query
would produce an available zero count on this emulator (run-7z3t9s79).
The current shad source handles EventIndex::ZpassDone only for PixelPipeStatDump;
the donor emits EventType::ZpassDone (0x15), so the result can remain unavailable
although the submission fence completes. No emulator/donor change or fabricated
query value is introduced. The fixture compares GL availability to an actual
vkGetQueryPoolResults call. A ready empty result must be zero; VK_NOT_READY must
produce GL_INVALID_OPERATION and leave the output canary untouched. This tests
the bridge contract and lifetime, not working hardware occlusion counters.

The standalone Orbis probe has no Cordial MCP endpoint. Game input/capture uses
the established private file-control harness. Proprietary/runtime inputs remain
local. No new package or physical PS4 test is part of this change.

## Verified evidence

98 host tests pass on the final build; the query test also passes ASan/UBSan.
Native run `build/orbis-loader-opt/emulator-runs/run-mnkke79r` passes the complete
integer fixture with Vulkan validation, emulator exit 0 and runner/display cleanup.
`build/query-pins-native-final-display/result.json` confirms the display result.
The real query reports native_status=VK_NOT_READY, available=0 and unchanged
result canary 999. This limit is explicit; no successful occlusion count is claimed.

Final ELF SHA-256:
- client_probe: `210250a0edb12b76ecfa3cb25a4aa2618b302a8fc87602eaaf6b211d1fc84943`
- integer_vertex_probe: `39c3e2c31e6463640fe3fb84fc1eaad31dd1c103a961329a917143f8567b0950`

Game regression is **not verified for this commit**. Both isolated-display
launches failed before the game runner started: Xwayland logged GL_OUT_OF_MEMORY
and a segmentation fault during glxinfo. The owned compositors exited with cleanup
complete (`build/query-pins-game-display/result.json` and
`build/query-pins-game-retry-display/result.json`). No Roblox session began and
no performance window was collected. A subsequent host GPU snapshot showed
21014 MiB used out of 24564 MiB, with several unrelated compute/graphics jobs.
Those jobs were not stopped. The prior target-pin game run remains the latest
valid game evidence; it must not be attributed to this newer binary.

Rollback is a scoped revert of the query-ownership commit. Serial scheduling
remains unchanged. Resume game validation when the isolated GPU display can be
created again; do not restart from stale lock/process assumptions.

## Remaining audit

Live program relinking is already rejected by glLinkProgram. glDeleteProgram
marks native programs retired; published pipeline/layout/module handles remain
until context destruction, and variant creation only appends. Do not add a new
per-frame program copy without evidence that these stable handles need it.
Keep the context-destruction guard across all submitted owners. Recheck device
configuration entrypoints when replacing the global detached-owner prohibition.

Readback currently assumes the single frame owner has waited; its raw entrypoint
rejects an active command but does not independently prove all other submissions
complete. The next frame-slot design needs submitted/completed serials per owner,
a drain operation for synchronous reads and active-query boundaries, and retirement
that does not temporarily overwrite another active recording in the context.
The donor queue epilogue and blocking presentation remain separate ownership work.

Follow-up: the isolated display recovered and the combined query-ownership plus
explicit-retirement build passed Horse Trials regression in run-96pzyhem. See
EXPLICIT_RECORDING_RETIREMENT.md for the newer ELF hashes, rendering/movement,
14.258 FPS single-window observation and successful normal cleanup. This clears
the pending game check on the combined build, not on the earlier exact binary.
