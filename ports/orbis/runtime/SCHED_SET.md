# Android sched_setscheduler boundary

The provider accepts Android's pid_t/int/one-int sched_param ABI. It rejects
negative targets, null parameters, invalid policy numbers and priorities outside
the policy domain, setting Android errno and retaining native errno. DEADLINE
requires sched_setattr and is rejected by this interface. RESET_ON_FORK is
recognised as a flag rather than a policy number.

On Linux, the request uses the actual sched_setscheduler call. On Orbis, Android
TIDs must not be passed to an unqualified BSD process scheduler interface. The
adapter supports target zero or the calling thread's native getthreadid. Other
TIDs return ENOTSUP until a lifetime-safe TID-to-pthread mapping is available.
Only NORMAL with zero priority and no reset flag is currently translated.
Real-time/BATCH/IDLE/EXT/reset requests return ENOTSUP; this is an explicit gap,
not a successful policy-change stub.

The native path queries scePthreadSelf's policy/priority, selects native OTHER
(policy 2), and calls scePthreadSetschedparam. It retains an existing OTHER
priority; when converting another policy it selects OTHER default 900. The
four-byte native priority record and default/policy values are evidenced by the
pinned emulator pthread and pthread_attr sources. Their physical Orbis semantics
remain INFERRED, pending console testing. Native errors propagate through the
existing kernel-to-Android translator.

The isolated emulator stores changed attributes but its setter contains a TODO
for actual scheduling enforcement. Therefore emulator success proves API calls
and attribute readback, not actual host real-time scheduling or PS4 timing.
The SDK libkernel exports ordinary sched_setscheduler, but export availability
alone does not prove Android per-thread target semantics.

A separate NDK worker validates errors, invokes the adapter for zero and its
explicit current TID, checks Android OTHER/zero and independent native readback,
and verifies native/guest errno isolation. The main thread's policy/priority
remain unchanged. Probe-only linker wrappers count two real setter calls. A
native denial injected before the real mutation maps EPERM and leaves the main
thread unchanged. No host real-time priority is requested by the test.

A no-op success control omits the native setter. The native readback fails at result 28 with zero setter calls because the worker
retained its previous policy; the final implementation restores the real call. Reports and source/artifact hashes are in verification.json sched_set.
The earlier existing mutex thread-name mismatch remains separately unresolved.

The first build attempt had a missing probe callback import; its old-artifact
runs are not verification of this change. The corrected fixture uses the same
weak callback mechanism as the existing scheduler reference and checks presence.
Only post-build reports recorded in the ledger count.

The actual client reaches waitpid before constructors/JNI_OnLoad. MCP cannot
attach before startup, so standalone NDK/native probes cover this boundary.
Physical scheduling, other thread targets, real-time mapping, client startup
and gameplay remain outstanding.
