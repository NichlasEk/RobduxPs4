# TLS registry partitioning (2026-10-30)

The stalled client run-fdotllk9 previously sampled 20.36% of all user-cycle
samples in the adapter's registry Guard and 4.48% in find_key. This is CPU
sample share, not wall time or proof of the rendering stall's cause.

TLS create/delete/get/set formerly shared the mutex/condition registry lock
and scanned one linked list. They now use a separate lock and 256 bucket
heads, with linked overflow and no new live-key limit. Monotonic guest IDs,
error translation, native destructor behavior and trace behavior are retained.
The TLS lock still spans native get/set: releasing it after resolving a key
would allow concurrent deletion/recycling of the native key. Mutex/condition
storage and locking are unchanged. No spin backoff or unsafe TLS cache added.

The synthetic Android NDK guest allocates 128 simultaneous keys, arranged in
64 pairs with colliding bucket indices. Four guest-created threads perform
80,000 reads with unique per-thread values and 800 mixed mutex operations.
It checks main-thread isolation, collision-chain deletion, stale-ID rejection
and fresh-key state. Existing destructor-round, once, condition, thread and
rwlock checks remain in the same native probe.

Validation:
- Old implementation plus the new fixture: run-x63bj7t5 PASS, 39.310 ms.
- Partitioned implementation: run-jlqiuv_9 PASS, 28.896 ms.
- Native tls_probe: run-igyjxpiy PASS.
- All three runners report cleanup complete. Native runner termination after
  PASS (-15) is expected.
- Host tests: 86/86 PASS (build/tls-registry-host-tests.log).

The single fixture timings are diagnostic observations, NOT a performance or
stability conclusion. Live-client evidence is recorded separately below.
Standalone Orbis has no Cordial MCP endpoint; its existing run-emulator.py
and control-client.py exercise the platform boundary without engine hooks.

## Live client run-76xase85

With Vulkan validation and startup hover seeding OFF, Zoo Tycoon loaded a
visible world and avatar. A two-second W hold at first spawn did not visibly
move it. Escape -> Respawn -> confirmation returned through the game's loading
screen to the world. A subsequent W hold moved toward the entrance; S moved
back and turned the avatar. Subsequent D/A holds visibly moved right/left. This separates respawn from the previously
confounded extra hover stream, within this run only. It does not establish
reliable first-spawn input or cross-run stability.

Fresh local evidence (ignored): build/tls-registry-world2.png and
build/tls-registry-after-w.png before respawn; build/tls-registry-respawn2.png,
build/tls-registry-respawn-w.png and build/tls-registry-respawn-s.png afterwards.
Visible text/rendering defects remain in the world.

Two ten-second 99Hz cycles:u samples during loading/respawn contain 2,273 and
2,339 samples. Adapter Guard accounts for 3.21% and 3.72%; malloc, __bin_chunk
and memset now dominate the owned-code samples. These active phases differ
from the earlier stalled capture, so this is NOT an apples-to-apples speedup.
Raw perf data stays local and ignored. Investigate allocation/upload churn
next if it remains hot in a matched scene; do not alter allocator semantics
based only on aggregate percentages.

Final result: the 600-second observation completed, emulator exit 0, cleanup
complete, 1,179 presentations and 34,123 looper polls. Zero VUID, RBXCRASH,
allocation-rejected or upload-continuation messages in client/emulator logs.
Zero continuations means this replay does not exercise the separate upload
budget rollover fix. The existing flags callback reported loaded=0/failed=1;
this run nevertheless entered the world. Presentation count is not FPS.
No physical PS4 validation and no general playability claim.
