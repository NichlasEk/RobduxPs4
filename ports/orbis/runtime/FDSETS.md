# Checked Android descriptor sets

__FD_SET_chk, __FD_CLR_chk and __FD_ISSET_chk use the Android x86-64 record:
1024 bits in sixteen 64-bit words, totaling 128 bytes. They validate descriptor
range 0..1023 and a declared capacity of at least 128 before touching memory.
SIZE_MAX denotes unknown capacity and is accepted; extra capacity does not extend
the descriptor range. The adapter uses memcpy to access each word and preserves
unrelated bits. No host/Orbis fd_set layout is assumed and errno is untouched.

The contract comes from the installed NDK sys/select.h and public
[AOSP bionic_fortify.h](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/private/bionic_fortify.h),
with dispatch in AOSP fortify.cpp. No implementation text was copied into the
adapter. These bit operations do not implement select/pselect or establish that
any descriptor is ready; the existing poll provider remains separate.

The real NDK poll fixture sets all 1024 bits in ascending order and clears them
in reverse order, comparing all 128 bytes to an independent byte array after
each operation. It checks both checked and unchecked NDK membership macros,
idempotent updates, unknown/extra capacities, surrounding canaries and errno.
The existing pipe/TCP/UDP readiness tests run afterward.

Nine host child cases combine SET/CLR/ISSET with a negative descriptor,
descriptor 1024 and capacity 127. Each must terminate with SIGABRT; core dumps
are disabled. A host-only no-op SET control fails the first membership readback
at line 21 with native errno preserved. The native fixture tests valid operations;
new fatal paths remain host-tested only. Null/inaccessible pointer behavior is
not an extension of the libc contract.

Final reports and hashes are recorded in verification.json. Physical PS4,
Roblox startup and gameplay remain unverified. SDK and emulator are unchanged.

Final evidence: 62 host tests, 20 poll repetitions, nine SIGABRT cases, no-op
SET control, two native fdset/poll executions and the actual client diagnostic.
Reports/hashes are under native_fdsets in verification.json. The next client
refusal is select, before constructors/JNI_OnLoad.
