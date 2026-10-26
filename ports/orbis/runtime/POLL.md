# Android poll adapter

The provider exports poll with the NDK's unsigned 32-bit nfds_t and copies each
Android int/short/short record through local native pollfd storage. The native
SDK's nfds_t is unsigned long; its libc poll object is empty and the function
is supplied directly by libkernel. Both record layouts are eight bytes, but
matching layout does not make every event bit compatible.

The six basic IN/PRI/OUT/ERR/HUP/NVAL bits match. RDNORM/RDBAND are 0x40/0x80.
Android WRNORM 0x100 maps to native OUT 4, while Android WRBAND 0x200 maps to
native 0x100. When native OUT is returned, only the write bits originally
requested by that guest entry are restored, including both bits when both were
requested. Readiness is counted per entry, including duplicate descriptors.
ERR/HUP/NVAL are delivered regardless of requested events. Negative descriptors
are ignored, including their event word, and receive zero revents.

Unknown bits fail with ENOTSUP. In particular, Android RDHUP 0x2000 must not
be sent as BSD POLLINIGNEOF, which means something different. Half-close still
produces normal readable EOF; no RDHUP emulation is claimed. The native event
contract follows [FreeBSD 9 poll.h](https://github.com/freebsd/freebsd-src/blob/releng/9.0/sys/sys/poll.h).
**INFERRED:** this is the physical Orbis contract; console testing is pending.

The explicit guest count ceiling is 65535, reserving one of the backend's
65536 entries for deferred-message-error wakeups.
Larger counts fail with EINVAL before accessing memory. A null array with a
nonzero count fails with EFAULT. Counts of zero really wait for the requested
time; negative timeouts retain the native indefinite wait. Allocations can fail
with ENOMEM. Other native failures translate errno without modifying the guest
array. Native errno is restored. Copies support unaligned records and only
revents is written back. Concurrent array mutation or descriptor close/reuse
is not certified.

## What the fixture measures

The NDK ELF uses a real native pipe and IPv4 TCP pair. It checks duplicate
entries, unaligned canaries, unchanged input fields, ignored negative FDs,
invalid FDs, both Android write aliases, read-normal readiness, partial reads,
empty queues, a delayed guest thread waking an indefinite wait, empty-array
and populated-array timeouts, HUP/EOF, and error/bounds handling. IPv4/IPv6 UDP
checks both ordinary and zero-byte datagrams: zero unread bytes still means a
readable datagram. TCP checks half-close and a reply in the remaining direction.
Native fixture setup supplies listen/accept/shutdown; this does not add those
as guest APIs. Urgent/band traffic and signal interruption remain unverified.

The host constant-zero control must fail. The saved pre-flag emulator rejects
the extended native request; the saved pre-shutdown emulator reaches TCP but
fails half-close. All controls use the same final guest binaries as the positive
run. Native shutdown error checks cover EBADF, ENOTSOCK, EINVAL and ENOTCONN.
The latter must use network errno conversion; the generic filesystem converter
does not translate Linux ENOTCONN to its Orbis value. See verification.json for
measured executions, hashes and repeat results.

Final verification: 49 host tests, 20 host repetitions, 32 affected/new native
probes and identical-artifact poll/socket repeats pass. Nine prior reports are
retained only for byte-identical guests. Cargo release and 1885 active Rust
tests pass (38 ignored). The official client now refuses freeaddrinfo before
constructors/JNI_OnLoad.

The emulator patch maps BSD normal/band flags to real host poll events. Its
former sys_shutdown always returned -1; it now shuts down the underlying socket
and reuses the existing socket error translator. The original emulator and SDK
archives remain unchanged. Physical PS4, client initialisation/login/gameplay,
full RDHUP support and complete Android socket APIs remain unfinished.


The subsequent [message adapter](MESSAGES.md) adds per-waiter pipe subscriptions
for deferred receive errors. They wake poll with POLLERR even with no requested
events. Invalid descriptors are recorded before allocating the pipe, preventing
internal descriptor reuse from hiding POLLNVAL. The fixture checks the 65535
entry boundary and rejects 65536 without touching the array. The message fixture
checks two waiting threads and detects disabled notifications. Historical test
counts above belong to the original poll milestone; current reports are in
verification.json's current_probe_reports and socket_messages sections.
