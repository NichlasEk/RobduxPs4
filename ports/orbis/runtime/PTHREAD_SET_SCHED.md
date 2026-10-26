# Android pthread_setschedparam

The pthread provider accepts the existing opaque thread handle and Android's
single-int sched_param. Errors are returned directly, leaving guest and native
errno unchanged. Null parameters, zero handles, invalid policies and invalid
priority ranges are rejected before native calls.

Linux hosts use their pthread_setschedparam implementation. Native Orbis
supports Android OTHER with priority zero: query the target native thread and
retain its priority if already native OTHER (2), otherwise select the existing
native OTHER default 900, then invoke scePthreadSetschedparam on that handle.
Real-time priority translation, other policies and reset-on-fork are unsupported.
The mapping follows the existing sched_setscheduler adapter; it does not map
Android zero directly to native priority zero. Arbitrary stale/invalid nonzero
thread handles are not validated by a new registry.

The NDK fixture changes a live worker from its parent and queries the result.
The worker independently reads native policy/priority and sets itself again.
The probe observes two native setter calls and unchanged parent scheduling.
Invalid input checks preserve guest errno. Probe-only backend EPERM is returned
as positive Android EPERM with unchanged guest/native errno and parent state.
A false-success control removes the native setter: target readback fails at 58
and zero calls are observed. The control is removed for final verification.

The pinned emulator's posix_pthread_setschedparam stores policy/priority but has
a TODO for _thr_setscheduler. Tests prove calls, translation and readback, not
actual CPU scheduling or fairness. Physical PS4 remains unverified. Host and
native emulator scheduler reports and artifact hashes are in verification.json.
MCP cannot attach before relocation, so NDK fixtures run via the real loader.

The actual client advances to if_indextoname, still before constructors and
JNI_OnLoad. No client startup or gameplay is established.
