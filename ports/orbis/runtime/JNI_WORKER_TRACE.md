# JNI lookup attribution during game startup

The standalone Orbis client probe has no Cordial MCP endpoint. Its existing
JNI table wrappers now record class, instance-field, instance-method and static-
method lookups with the native thread name and immediate caller address.
Static-method misses were previously absent from the report. The wrappers call
the original implementation and return its result unchanged. The additional
report preserves native and guest errno and stops after 8192 records. It logs
names/descriptors and lookup success, never argument values or object contents.
This is lookup tracing, **not** tracing invocations through cached method IDs.

## Observation, 2026-10-30

Native client build and host client build pass. Four relevant host tests pass:
jni_roundtrip, webrtc_audio_jni, activity_boundary, client_bootstrap_boundary.
The already captured run-6ypxkwxg is the pre-instrumentation control: Home,
Steal An Egg details, Play, start count 1, PC0x20371e503/read0x11600.

Instrumented run-6cxi8lwe follows the same route and reaches the same fault.
It records 260 lookups (58 missing): 229 on Main, 22 on cordial-guest and nine
on RBX Worker B. No lookup is recorded on the faulting RBX Worker A. The trace
limit is not reached. Vulkan log has zero VUIDs/validation errors.

- ActivityThread/currentActivityThread/getApplication and SharedPreferences
  misses occur on cordial-guest before Home. This does not establish whether
  their absent side effects matter later.
- gameActivity_onDidLogInReceived is missing on Worker B before Home.
- The final lookup is gameActivity_onExperienceStart()V, found on Worker B;
  the existing callback counter advances to 1. The fault is on Worker A.
  Thread attribution here is the lookup's thread; the counter itself does not
  identify a thread.
- Immediate callers are common JNI wrapper sites (e.g. 0x2074aa4a2 for the
  NativeHelper method lookups). They do not identify the internal worker task.

This narrows the observation: no new failed lookup appears between Play and the
fault. It does **not** exonerate JNI, identify the null object's type, or prove
an internal engine bug. Cached method invocations and effects of earlier missing
framework calls remain possible. The port is still not playable.

Next discriminating work should follow the worker stack/task after the launch
notification and the actual native-to-framework invocation boundary. Do not
assign a task name from the nearest exported symbol, or implement a speculative
Java class merely because it appears in this list.

Private evidence stays in build/jni-worker-{build,host-build,tests,run}.log and
the run directory; no client data or session values belong in Git.

## Invocation boundary, 2026-10-30

Use `run-emulator.py --client-jni-call-trace` with the existing client/activity
options. This opt-in marker wraps virtual and static method calls, all ten
return types and the variadic, V and A entry points. It does not wrap nonvirtual
calls, constructors, field access or other native APIs. Existing lookup records
include an opaque method identity to correlate cached calls. A null method ID
cannot be resolved to a name from that identity; never associate it with the
last missing lookup merely because both are zero.

The first 20,000 calls get paired enter/exit records (or unwind for a C++
exception), native thread/caller and a non-consuming pending-exception check.
No argument or return values are printed. Native/guest errno are preserved.
The original table is captured once, since each attaching thread creates a new
environment; repeatedly overwriting it would race with active calls. This
instrument is scoped to the single VM in client_probe.

Host/native builds pass. The new jni_call_trace test checks variadic promoted
arguments, V/A forwarding, wide integer/object returns, void exceptions, errno,
installation on another environment/thread and the recording limit. All 85
host tests passed; after adding pending-exception reporting the dedicated test
passed again with a pending exception preserved throughout. The runner also
passes Python syntax compilation.

- run-kqj_xvjz: first invocation trace, Home/details/Play, same Worker A fault.
  getAllocatableBytes runs and returns on both workers; onExperienceStart runs
  and returns on Worker B. No pending-exception field in this initial version.
- run-5lhvupx2: final version with exception checks. All 245 calls have paired
  exits, below the cap; no outstanding wrapped invocation at the recorded
  fault. Worker's three getAllocatableBytes calls (IDs 198/220/221) return on
  Worker A with pending_exception=0. onExperienceStart (243) returns on Worker B
  with pending_exception=0. The fault remains Worker A PC0x20371e503/read0x11600.
  Vulkan log records zero VUIDs/validation errors.
- ClassLoader.findClass (244) returns on cordial-guest with an exception.
  The emulator's existing exception message identifies DeviceUtils. Earlier
  exceptions name PlatformSystemDialogHandler and SystemThemeProtocol; later
  entries show pending_exception=0. These are real framework gaps, not causal
  proof for the worker crash. DeviceUtils was already absent in the supplied
  dex declarations and observed in earlier runs; do not invent it as a fix.

The immediate failure is not inside one of the wrapped method calls in this
run. This does not prove earlier JNI effects harmless or exclude the untraced
entry points. Next follow Worker A's native task/stack after the callbacks;
retain this instrument for correlating any later framework change. No gameplay
or physical-device acceptance. Local evidence: build/jni-call-*.log and the two
private run directories. No APK, core or session material is committed.
