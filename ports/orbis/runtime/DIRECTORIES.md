# Android directory streams on Orbis

`opendir`, `readdir` and `closedir` own native descriptors opened with
`O_RDONLY | O_DIRECTORY | O_CLOEXEC`. Relative paths use the existing guest
working directory. Each stream has its own buffer, result record and mutex.
The caller must synchronise closing a stream or retaining a returned record
across another read of that same stream.

The adapter reads native `getdents` records directly. The SDK's `readdir`
expects a negative errno return from its backend and cannot be used with the
POSIX `-1`/errno contract. Orbis records have a 32-bit inode, a two-byte record
length, a type and a one-byte name length. Android x86-64 records have a 64-bit
inode, an eight-byte cookie and a name at offset 19 (280-byte structure).
Records are copied into a zeroed Android structure with an eight-byte aligned
record length. The host build reads Linux `getdents64` through the same buffered
stream implementation.

Every record is checked for header size, record bounds, a terminating NUL and
name length before copying. Orbis name lengths must agree with the terminator.
Unused zero-inode records are skipped. EINTR is retried; other native failures
are translated to Android errno without changing native errno. EOF leaves
Android errno unchanged. Closing frees the stream even if native close fails.

Orbis has no Linux `d_off` in these records. The adapter supplies a stream-local
ordinal token, **not a native file offset**. `seekdir`, `telldir`, `rewinddir`,
`fdopendir`, `dirfd` and the separate `*64` symbol names are not exported. The
three imported functions do not require seeking. Concurrent directory mutation
and allocation failure are not covered by the current fixture.

## Verification

The real Android NDK fixture loads through the Bionic linker, since the PS4
client still fails relocation before its MCP control surface can start.
It enumerates 406 entries with multiple buffer refills: dot entries, 400 regular
files, a subdirectory, a valid symlink, a dangling symlink and a 255-byte name.
Every entry's inode and type are compared with `lstat`; omissions and duplicates
fail. Interleaved streams must not overwrite each other's returned storage.
Absolute and relative paths, repeated EOF, ENOENT/ENOTDIR and native errno
isolation are checked. Separate threads enumerate independent streams.

The host harness additionally checks CLOEXEC, actual descriptor closure, 64
open/close cycles, EBADF after external descriptor closure, malformed backend
records, overlarge read counts, EACCES and an interrupted read followed by real
entries. A false-EOF provider is a negative control. It must fail the fixture.

The independent Linux shadPS4 patch fixes host-backed directory inode/type
reporting, dangling-symlink enumeration, ownership of the stored directory path
and an empty-vector write during record construction. `lstat` shares the same
32-bit inode conversion. Common path resolution and `lstat` accept paths below
4096 bytes so a 255-byte component works beneath a mount; other emulator APIs
still have their existing 255-byte whole-path limits. PFS/overlay edge cases,
Windows and physical PS4 behaviour are unverified. The original SDK is unchanged.

The saved emulator before these changes fails the inode assertion. An
intermediate run then exposed the old whole-path limit through the long name;
those failed runs are retained as diagnostics. Exact final runs and hashes are
recorded in `../verification.json`; earlier sections describe their own
historical milestones, not rebuilt artifacts.

Final validation: 43 native probes and one directory repeat pass. All 51 host
tests, 20 directory repetitions, Cargo release and 1885 Rust tests pass (38
ignored). The final negative control uses identical eboot/guest artifacts.
At that milestone client relocation advanced to `getauxval`; the later
[auxiliary adapter](AUXILIARY.md) and ancillary helper advance it to `recvmmsg`.
Constructors and JNI_OnLoad have not
run. This is not client startup or physical-console evidence.
