# Worker pthread-key observation

`run-emulator.py --client-tls-trace` enables bounded metadata at the existing
pthread-key adapter before loading the client. It logs successful key creation
and deletion, set results with an immediate native readback comparison, and the
first get / subsequent pointer changes per key and thread. Values are compared
internally but only a nonnull bit is printed, never pointer values or contents.
Thread names and caller addresses identify the boundary. Native/guest errno
are preserved. Native failures and invalid-key set/get are recorded; early
create validation/allocation failures and failed deletes are not covered.

Get records are observations, not invariant failures. POSIX clears a key before
calling its destructor, so a nonnull-to-null transition can be correct. Same-
value reads are suppressed. The 256-key per-thread census and 16384-event global
limit report exhaustion; neither is a claim of complete TLS implementation
coverage. Diagnostic storage uses the host runtime's TLS, independent of the
Android-facing key map. The flag is off by default for the real client.

## Measured 2026-10-30

Native mutex_probe run-tngrxgvs passes with tracing enabled: concurrent key
isolation, once publication, destructor rearming/rounds and stale-ID rejection
retain their existing assertions. Its 33 records contain no readback mismatch;
two invalid-key operations are deliberate fixture cases. All 85 host tests pass,
including the same fixture with tracing active. Host/native builds and runner
Python syntax compilation pass.

Real-client run-8prz1epr reaches Home, game details and Play, then reproduces
PC0x20371e503/read0x11600. It emits 681 events: 13 creates, 350 sets and 318 get
observations. Every set reads back the same value; no recorded operation error,
readback mismatch or trace/census exhaustion. Worker A and B each set key1 and
read a nonnull value; no later pointer transition is recorded on those named
workers before the fault. Other threads do change values. All 81 observed shader
links succeed after the previous six-UBO fix.

The supplied library's ELF declaration tables have no PT_TLS segment and no
undefined __emutls_get_address / __tls_get_addr helper. Its imported key calls
are the four pthread key operations this adapter handles. That does not inspect
or identify any statically linked internal TLS implementation. In particular,
this evidence does not prove the contents/lifetime of a nonnull pointed-to
object correct. No raw object data, cookies or shader sources were read here.

No causal correction was established. The result weakens lost adapter key state
as the explanation for this run; it does not identify the worker task or rule
out earlier initialisation/lifetime errors elsewhere. Next work should follow
native task initialisation or an independently reproducible boundary defect,
not add another guessed class stub. The standalone Orbis process has no Cordial
MCP endpoint; use the existing native runner/controller. Private evidence:
build/tls-worker-*.log and the two run directories. No physical-device or game-
world acceptance is claimed.
