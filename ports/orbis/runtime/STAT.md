# Android stat, fstat and lstat

Android x86-64 stat is 144 bytes with 8-byte alignment. Device, inode and link
count occupy the first three 64-bit fields; mode is at byte 24, size at byte 48,
and timespecs start at byte 72. The NDK fixture asserts these independently.
The adapter copies fields explicitly and zeroes Android padding; it never passes
an Android output buffer to native stat/fstat. Failures leave that buffer intact,
translate errno and preserve native errno. stat and lstat resolve relative names through
the shared guest working directory.

There are three layouts here, not two: the kernel's 120-byte Orbis structure has
a 16-bit mode, but the installed SDK exposes a 128-byte structure with 32-bit
mode_t and size at byte 80. The loader already had a kernel-to-SDK fstat conversion. io.c now shares
that conversion with stat, calling sceKernelStat/sceKernelFstat using the explicit
kernel layout. Android conversion operates on the resulting SDK struct stat.
Bootstrap directory validation also uses this corrected stat boundary.

Tests use a real NDK struct stat consumer for distinct seeded fields, high-bit
unsigned identities, a large link count, sizes/blocks above 32 bits, negative
and post-2038 times, nanoseconds and zero padding. Truncating the link count to
8 bits fails that test. File tests cover directory/regular type, relative paths,
a sparse size above 8GiB, unchanged file position, stat/fstat modification-time
agreement, ENOENT/EBADF and unchanged output/canaries on failure. Host tests and
hash-matched native reports are recorded under file_metadata in verification.json.

The original pinned emulator synthesised permission bits, IDs, link counts and
allocated block counts. The later permission patch now uses actual host modes,
sizes, blocks and times for host-backed paths and regular-file descriptors.
UID/GID were added by the later identity patch; device/inode identities, link
counts and non-host metadata remain incomplete. Native probe success
proves ABI conversion and the tested file operations, not all metadata semantics. The seeded conversion tests check how those fields are copied;
physical PS4 metadata remains untested. No emulator metadata success stub was
added by this milestone.

fstatat, device-number encoding across filesystems, special file types,
filesystem races and physical PS4 remain unverified.
At this milestone the client diagnostic reached missing fcntl without constructors.
Cordial MCP cannot exercise this pre-client Orbis ABI.

## Native lstat binding

The SDK's lstat wrapper calls fstatat, which returns ENOSYS. libkernel exports
an independent lstat entry with the kernel stat layout. Loader executables use a
build-only libc archive excluding exactly lstat.lo; the preparation script checks
the pinned source hash and preserves all 1480 other members byte-for-byte, including
duplicate names. The original SDK stays untouched. Other standalone probes retain
their original link policy.

The loader's calls use cordial_loader_lstat. Linker --wrap=lstat also routes
compiled SDK/libc++ callers through that conversion; its weak __real_lstat
reference imports the libkernel entry. This prevents SDK-sized output buffers
from being interpreted directly using the smaller kernel layout. Before FSELF
packaging, check-native-lstat.py rejects a defined lstat (the old SDK wrapper)
or a missing libkernel dependency. A deliberately bad linked ELF fails the guard;
an altered SDK is rejected before replacing the overlay destination.

The NDK fixture distinguishes regular files, directories, links, chains,
dangling links and trailing-slash semantics, including ENOENT/ENOTDIR and output
canaries. A separate native SDK caller checks its own layout and non-following
behaviour; the prebuilt C++ library is exercised through symlink_status as well. Replacing guest lstat with stat fails the test. Emulator fixtures are
real host symlinks staged in the isolated data mount and described by a hashed
manifest; this does not prove symlink creation on a physical PS4. The independent
emulator patch implements its missing lstat import with actual host lstat and
converts path-resolution exceptions into errors. A prepatch emulator is retained
for the same-artifact negative control. The synthetic readlink-only
/proc/self/exe entry still has no virtual lstat metadata; procfs is incomplete.
See verification.json `lstat` for exact evidence and limits.
