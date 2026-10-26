# Android attribute priority storage

pthread_attr_setschedparam and pthread_attr_getschedparam use the existing
external attribute registry. Android x86-64 sched_param is one int; native
attribute objects and native priority scales are never treated as guest storage.
New attributes start with priority zero. The setter stores any int, as Bionic
does, rather than validating against the host's real-time range. Invalid objects
and null parameter pointers return EINVAL; a failed getter leaves output alone.

This is attribute configuration, not a setter for a running thread. Bionic's
default SCHED_NORMAL attributes have neither explicit nor inherit flag set;
pthread_create's compatibility branch then inherits scheduling without applying
the stored priority. Native attributes retain their existing inheritance mode.
No policy/inheritance setter, real-time mapping or effective priority change is
added here. Those will require translating Android policy, inheritance flags and
native priorities together. Do not forward an Android priority into the Orbis
256..959 domain just because both parameters contain an int.

For pthread_getattr_np, priority is captured through the existing scheduling
query adapter when the attribute snapshot is created. That adapter only maps
Orbis OTHER. A native policy outside that mapping leaves an explicit ENOTSUP
in the snapshot; the getter preserves output on failure. A subsequent setter
replaces the snapshot priority and clears that query error.

Source audits, fetched from official Bionic and hashed in verification.json:
https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/pthread_attr.cpp
https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/pthread_create.cpp
See setschedparam/getschedparam and __init_thread scheduling compatibility logic.
Local NDK sched.h establishes the one-int parameter layout.

The NDK fixture checks initial zero, 1/99/-1/INT_MIN/INT_MAX/zero round trips,
errno and adjacent canaries, destroyed objects and four configured thread
creations with stored priority 99 plus one default creation. Host execution
observes OTHER/zero and matching attribute snapshots. The first native test
incorrectly assumed every child maps to OTHER and failed result 130. Measured
native emulator behaviour is ENOTSUP for all five child scheduling queries;
matching attribute getters fail honestly and leave output unchanged. The revised
test accepts only success with OTHER/zero or this explicit unsupported result.
It does not claim native inherited priority or real-time scheduling verification.

A control that discards the stored priority fails the fixture round trip at result 32; the normal setter was restored.
Final results and artifact/source hashes are in verification.json attr_sched.
MCP cannot cover this boundary while client relocation prevents startup; these
are standalone NDK/native probes. Physical-console behaviour remains unverified.
