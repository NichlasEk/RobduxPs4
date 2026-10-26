# Android pipe descriptors

pipe now creates a real native pipe and publishes the two 32-bit descriptors
only after successful creation. The Orbis libkernel import uses its own __error
cell, which is captured and restored separately from SDK errno. Failures are
translated into guest errno. Null output returns EFAULT before calling native
code. Arbitrary inaccessible non-null guest pointers are not guarded.

The NDK fixture checks descriptor order and access modes, initial blocking and
close-on-exec flags, exact bytes including an embedded NUL, partial reads,
nonblocking EAGAIN, EOF after closing the writer and EBADF after closing the
reader. A probe-only wrapper injects EMFILE and verifies that both original
output values and surrounding canaries survive. Production has no injection.

The native import was already used internally by event-counter waiters. The
pinned emulator implements it with real host pipes and owned device handles;
no emulator or SDK change was needed. Physical PS4 remains untested. These
checks do not establish cross-process inheritance, signal/EPIPE behaviour,
concurrent write atomicity, pipe2 flags or resource-exhaustion recovery.

Host descriptor and read-only suites and native emulator probes pass. Swapping
the published endpoints fails fixture 620 before I/O; the control was removed.
The MCP cannot attach before client relocation, so the fixture uses the actual
Bionic linker with independently compiled NDK calls. Exact reports and hashes
are in verification.json.

The real client advances to the missing ldiv import. This is still before
constructors/JNI_OnLoad, with no client startup or gameplay proof.
