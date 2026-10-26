# Android scheduler priority range queries

sched_get_priority_min/max report the Android policy domain. FIFO and RR are
1..99; NORMAL/OTHER, BATCH, IDLE, DEADLINE and EXT have static priority zero.
Unknown policies, including RESET_ON_FORK combined with a valid policy, return
-1 with Android EINVAL. Successful calls preserve guest errno. Native errno is
preserved on both paths. No native scheduling operation is performed.

Bionic's SYSCALLS.TXT forwards these APIs to the kernel. The audited Android
common android16-6.12 kernel/sched/syscalls.c switch and include/linux/sched/prio.h
(MAX_RT_PRIO=100) establish the values. The current installed NDK linux/sched.h
also defines EXT=7, so the adapter includes that query value. The older
android14-6.1 reference lacks EXT; this is a deliberate current-NDK policy-domain
choice, not a claim that every Android kernel supports EXT. Source URLs/hashes
are in verification.json scheduler_ranges.

A returned range does not implement a policy on PS4. Native FIFO/RR priorities
have a different direction/domain, and setting a scheduler or translating live
thread priorities remains separate work. Do not pass these integers directly
to a native real-time setter.

Four NDK workers test all seven known policies, the reset flag on each, reserved
policy 4, negative values, 8, INT_MIN and INT_MAX. They check minimum/maximum,
success/error errno and the worker's private native errno. Host results also
match direct Linux range queries on this machine. The negative control returns
767 as FIFO/RR maximum and fails all four workers at 601. Normal source restored.

The first native run passed these new checks but failed the existing thread-name
fixture at result 121 (parent-assigned name mismatch). An unchanged rerun passed.
The cause is unresolved; no test requirement or native/emulator implementation
was changed to hide it. Final runs are recorded separately. This is not a claim
of whole-suite timing stability or physical-console success.

Actual client relocation reaches sched_setscheduler. Constructors/JNI_OnLoad,
frames and gameplay have not run. MCP cannot attach before client startup, so
standalone NDK/native probes cover the current ABI boundary.
