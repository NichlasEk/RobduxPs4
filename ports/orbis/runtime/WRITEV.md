# Vectored writes and 64-bit positioned reads

The Android x86-64 provider exports writev using the 16-byte iovec layout,
and pread64 as an alias of the existing 64-bit pread adapter. The client passes
both imports and next refuses relocation at ptrace. No constructors or
JNI_OnLoad have run.

For ordinary descriptors writev makes one native call and returns its actual
byte count, including short writes, without retrying. It validates the vector
count (0 through 1024), aggregate SSIZE_MAX bound and null nonempty buffers.
Native kernel __error and SDK errno are distinct cells: both are preserved,
and failures are translated into Android errno. Copying the vector list can
fail with ENOMEM. Arbitrary inaccessible guest pointers are not guarded.

Virtual event counters use each vector as a separate counter write. A later
failure returns an already successful prefix and preserves guest errno. Two
four-byte vectors are not joined into an eight-byte counter write. This matches
the local Linux eventfd/writev experiment and the legacy per-vector callback;
it is not a claim covering all Linux kernel versions. Epoll/timer descriptors
reject nonempty vector lists without touching their underlying resources.

The NDK fixture verifies exact file bytes including an embedded NUL, offsets,
zero-count writes, invalid vectors, errno isolation, counter accumulation and
partial counter success. A probe-only linker wrapper writes an actual three-byte
prefix while counting calls; a second mode injects EAGAIN. Production code has
no injection. A negative control returning the requested total instead of the
native short count fails fixture line 587; the control was removed.

pread64 reads a known byte at (1 << 33) + 123, leaves the stream offset unchanged,
and rejects negative offsets. Host normal/read-only suites and native emulator
probes cover these cases. See verification.json for exact reports and hashes.

The emulator regular-file writev implementation loops over vectors under a
file mutex. These tests do not establish physical-console atomicity, socket
backpressure, concurrent pipe writes or async-signal safety. Native PS4 hardware
remains untested. The MCP cannot attach before client relocation; these tests
therefore load an independent NDK fixture through the actual Bionic linker.
