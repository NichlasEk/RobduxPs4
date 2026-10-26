# Fortified sendto

__sendto_chk takes fd, data, byte count, compiler-known capacity, flags,
destination address and address length, in that order. It aborts if the count
exceeds capacity, then delegates to the existing sendto adapter. Native errno
and Android flags/addresses/errors remain handled by that adapter. A count
larger than its supported signed-int backend domain returns EMSGSIZE when
capacity permits it; this wrapper does not add a separate SSIZE_MAX abort.

The contract was checked against the installed NDK headers and public
[AOSP fortify.cpp](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/fortify.cpp).
The implementation adds a boundary check to existing project code; no AOSP
implementation text was copied.

The real NDK sockets fixture checks exact-capacity binary payloads over IPv4
and IPv6, both connected and explicitly addressed UDP sockets, native address
readback, zero-length packets with null data, receive canaries, bad descriptors,
large-count error policy and errno isolation. Existing TCP, flags, options and
ICMP error tests remain active in the same fixture.

A host child passes count 5/capacity 4 and must terminate with SIGABRT before
an invalid descriptor is used. Core dumps are disabled. A separate host control
reports success without sending; the guest fails its actual receive at line 66
with native errno preserved. These controls are harness-only. Fatal termination
for this new entry is not yet exercised natively or on physical PS4.

Current reports, exact artifacts and regression scope are in verification.json.
Native emulator execution does not establish physical PS4 behavior or Roblox
startup/gameplay. SDK and emulator are unchanged by this adapter.

Final verification: 62 host tests, 20 socket repetitions, host fatal/no-op
controls, two native socket executions and the actual client diagnostic pass.
Reports and hashes are under native_checked_send in verification.json. The next
actual client refusal is accept4, before constructors/JNI_OnLoad.
