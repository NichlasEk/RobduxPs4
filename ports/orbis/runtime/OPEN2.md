# Fortified descriptor operations

The Android __open_2 provider checks the Android O_CREAT and complete O_TMPFILE
bit patterns before delegating to the existing descriptor open adapter. Either
requires a missing mode argument and aborts. O_DIRECTORY alone is allowed.
Valid calls inherit guest working-directory resolution, native flag translation,
Android errno and native errno preservation from the existing implementation.
The ordinary open adapter's unsupported flags remain explicitly rejected.

This contract was checked against the installed NDK fortify/fcntl.h and
[AOSP open.cpp](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/open.cpp),
observed blob bd8685a3ad8e294670c39725693bc903858a3150. The small adapter uses
existing project code; no AOSP implementation was copied.

The real NDK descriptor fixture opens and reads a seeded binary payload, verifies
CLOEXEC, attempts a forbidden write, opens a directory with O_DIRECTORY, and
checks missing path, wrong type, invalid access mode and unsupported flags.
Host child processes exercise O_CREAT and O_TMPFILE both alone and with O_RDWR,
plus oversized-buffer and SSIZE_MAX violations in read, write and readlink. All ten
must die from SIGABRT, without creating the requested path. Core dumps
are disabled. A host-only negative control turns the read-only request into
O_RDWR; the fixture must reject the resulting successful write.

Native descriptor execution tests the valid/error paths through the same NDK
fixture. Fatal signal termination for this new entry is host-tested only;
physical PS4 execution remains unverified. See verification.json for final
reports, artifact hashes and regression scope. A passing client diagnostic
still means an observed loader refusal, not Roblox startup.

__read_chk, __write_chk and __readlink_chk check both SSIZE_MAX and the caller-provided buffer
capacity before calling the existing read/write adapters. Their contract was
checked against [AOSP fortify.cpp](https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/bionic/fortify.cpp).
The NDK test checks exact-size binary writes/reads, buffer canaries, zero-length
null buffers, descriptor errors, bounded readlink results without added NUL,
and preserved errno. Ordinary file position
semantics and socket pending errors remain delegated to the existing adapters.
No AOSP implementation text was copied into the runtime.

Final evidence: 62 host tests, 20 descriptor repetitions, ten SIGABRT cases,
the writable-open control, two native descriptor executions and the actual client
diagnostic. Both native descriptor runs include 20 lock readbacks. Recorded under
native_fortified_descriptors in verification.json. The client next refuses
__sendto_chk before constructors/JNI_OnLoad. SDK and emulator remain unchanged.
