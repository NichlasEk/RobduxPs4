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
