# Android filesystem statistics

statvfs now resolves a guest path and publishes a zero-initialised 112-byte
Android x86-64 result only after the backend and conversion succeed. Host builds
use real statvfs. On Orbis the SDK wrapper calls statfs but never populates its
caller output; the adapter therefore opens the resolved path read-only and
calls the native _fstatfs import into 4096 bytes of private storage. The query
fd is closed on all paths. Kernel __error and SDK errno are handled separately.

The conversion reads a 200-byte BSD prefix: version/type, mount flags, fragment
and optimal-I/O sizes, 64-bit block/node counters, namemax and two-word fsid.
Known version 0x20030518 and nonzero block sizes are required; absent output or
an unknown version gives EIO without modifying guest output. Android f_bsize
comes from BSD f_iosize; f_frsize comes from f_bsize. Negative signed availability
counters retain their unsigned bit pattern, following the FreeBSD conversion
rather than inventing a free-space value. f_favail follows f_ffree. Flags are
mapped individually (readonly/nosuid/noexec/sync/noatime/nosymfollow), not copied.

Layout references are the local SDK bits/statfs.h and FreeBSD 9 sys/sys/mount.h:
https://raw.githubusercontent.com/freebsd/freebsd-src/releng/9.0/sys/sys/mount.h
The latter defines a two-word fsid; the SDK header declares only one word
there, so its declaration is not used for this conversion. The prefix contract on physical PS4 is INFERRED and remains
unverified. Other structure versions are rejected. Reading only the prefix
avoids relying on differing mount-name tail lengths. The native read-only open
can impose stricter path access than a direct kernel statfs query; sockets and
special descriptors are not claimed. No statvfs64/fstatvfs aliases are added.

The separate emulator supplies _fstatfs/fstatfs from real host fstatvfs for
regular open files and statvfs of a directory's host path. Directory renames are
not modelled as stable open-directory handles. It encodes only the statistics
prefix and zeros the unmodelled mount names, filesystem type and activity
counters. It does not fabricate capacity. The old backend fails with EIO; the updated one matches an independently staged Python
os.statvfs reference for sizes, total blocks/nodes, fsid, flags and namemax.
Free counters are checked for bounds rather than exact snapshots under activity.

The NDK fixture checks 112-byte layout, surrounding canaries, reserved zeroes,
real reference fields, missing/null paths and untouched output on failure.
Synthetic BSD data independently checks different block/fragment sizes, values
above 32 bits, negative available counters, both fsid words and all translated
flags. Invalid version and zero size leave the conversion output untouched.
A negative control uses fragment size for f_bsize; the same fixture rejects it at line 655; the control was removed.
MCP cannot attach before relocation, so these calls run via the real Bionic
loader. Exact reports and hashes are in verification.json. Physical PS4 and
Roblox gameplay remain unverified; the client next stops at mallinfo.
