# Android file allocation boundary

posix_fallocate and its 64-bit alias now use the shared descriptor provider.
Android x86-64 off_t is 64 bits. Bionic posix_fallocate calls fallocate and
returns errno directly on failure while preserving the caller's errno. It does
not return -1 as ordinary file operations do. Source: vendored
third_party/mcpelauncher-linker/bionic/libc/bionic/posix_fallocate.cpp.

The SDK exports both posix_fallocate and fallocate from libc.a, but their
extracted objects both set native errno 78 (ENOSYS) and return -1. The adapter
normalises either that convention or a proper positive native error result into
Android errno, preserving SDK and guest errno. It validates negative offsets,
nonpositive lengths, signed range overflow and negative descriptors before the
backend call. Virtual event/epoll/timer descriptors return explicit ENOTSUP so
the backing resource is never sent to the filesystem allocator. This is an
unsupported-operation boundary, not a claim of matching Linux anonymous-inode
error precedence in every combination.

There is no usable allocation export in the inspected SDK libkernel dynamic
symbol table. Header syscall constants alone do not establish a callable native
API. No raw syscall or unverified filesystem ioctl is invoked. Native allocation
therefore remains unavailable: the SDK backend reports Android ENOSYS. No
ftruncate/write-loop fallback pretends to guarantee reserved physical storage.
A real native backend remains required if the client needs allocation success.

The NDK fixture verifies direct error returns and unchanged errno, both aliases,
range rejection, file position, original data, file size and zero-filled extended
bytes after host success. Host backend allocation succeeds and a second request
does not shrink the file. Native emulator backend returns ENOSYS and leaves the
four-byte file unchanged. An event counter containing seven is refused and can
still be read as seven afterwards. Native errno is checked separately by the
probe. Host descriptor and readonly suites pass.

The control forwards the raw SDK result and fails fixture line 548 with guest
errno still 77: -1 is not Android's required positive ENOSYS. The proper adapter
is restored before final tests. Reports and artifact/source hashes are under
verification.json posix_fallocate. This does not prove reserved storage on PS4
or behaviour under disk exhaustion/concurrent modification.

Actual client relocation reaches sched_get_priority_max, before constructors or
JNI_OnLoad. MCP is unavailable until startup, so standalone NDK/native probes
exercise the boundary. No frame, gameplay or physical-console result is claimed.
