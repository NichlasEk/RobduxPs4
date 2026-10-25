# Android stat and fstat

Android x86-64 stat is 144 bytes with 8-byte alignment. Device, inode and link
count occupy the first three 64-bit fields; mode is at byte 24, size at byte 48,
and timespecs start at byte 72. The NDK fixture asserts these independently.
The adapter copies fields explicitly and zeroes Android padding; it never passes
an Android output buffer to native stat/fstat. Failures leave that buffer intact,
translate errno and preserve native errno. stat resolves relative names through
the shared guest working directory.

There are three layouts here, not two: the kernel's 120-byte Orbis structure has
a 16-bit mode, but the installed SDK exposes a different structure with 32-bit
mode_t. The loader already had a kernel-to-SDK fstat conversion. io.c now shares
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

lstat/fstatat, symlink behavior, device-number encoding across filesystems, special
file types, filesystem races and physical PS4 are not verified. The SDK lstat
object routes through Linux-style fstatat constants, while libkernel separately
exports lstat; that symbol-resolution boundary needs investigation before export.
At this milestone the client diagnostic reached missing fcntl without constructors.
Cordial MCP cannot exercise this pre-client Orbis ABI.
