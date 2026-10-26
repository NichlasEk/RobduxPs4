# Accept with descriptor flags

The accept4 provider validates Android SOCK_NONBLOCK/SOCK_CLOEXEC bits before
accepting a connection. It shares native address conversion and error handling
with accept. Both flag states are explicitly applied to the accepted descriptor;
ordinary accept requests neither flag. A setup failure closes the accepted
socket before copying the caller's address. Native errno remains isolated.

This implementation uses native accept followed by fcntl. The requested flags
are correct on return, but creation and CLOEXEC are not atomic with concurrent
fork/exec. Native atomic accept4 and setup-failure injection remain unverified.
This limitation is not hidden by the emulator or a success-only stub.

The real NDK socket fixture exercises all four flag combinations for IPv4 and
IPv6, reading back F_GETFL/F_GETFD and exchanging distinct payloads in both
directions. A bounded peer address has surrounding canaries. An invalid-flags
call preceding every valid call must fail without consuming the connection or
changing the address output. Empty nonblocking queues and invalid descriptors
return EAGAIN/EBADF. Existing plain accept capacity/WAITALL/half-close checks
remain active.

A host-only control discards just the supported requested flags while retaining
unknown-bit rejection. It fails the nonblocking readback at line 142 with native
errno preserved, after both IPv4 and IPv6 ICMP error tests have completed.
The earlier control attempt discarded unknown bits too and failed prematurely;
its output is retained in build/accept4-host-negative.log. The final control is
build/accept4-host-negative-final.log.

See verification.json for final reports, artifact hashes and regression scope.
Physical PS4 behavior and Roblox startup/gameplay remain unverified.

Final evidence: 62 host tests, 20 socket repetitions, ignored-flags control,
two native socket executions and the actual client diagnostic. Exact artifact
hashes and cleanup are checked under native_accept4 in verification.json.
The client now resolves accept4 and next refuses __FD_SET_chk before
constructors/JNI_OnLoad. SDK and emulator remain unchanged.
