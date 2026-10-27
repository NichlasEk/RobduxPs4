# Real-client SQLite startup: metadata and record locks

The fresh unmodified client in `run-n6ov6i3z` reached EGL but logged four
"file unlinked while open" warnings, SQLite lock errors, and two cache-database
failure lines. Its rbx-storage.db was empty. These are earlier storage failures,
not an explanation of the later GLES3 capability rejection.

## Two distinct fixes

The pinned verifier copied host stat metadata without st_nlink. The first
emulator-only patch restores it. A real named file has one link; after unlink,
its still-open descriptor has zero. Stat/fstat inode and device agree.
`run-b9u8xohz` fails the new assertion on the old verifier;
`run-1p7y3f7j` passes on the fixed one. The intermediate actual-client run
`run-efi_7aee` loses the unlink warnings but retains SQLite locking errors.

The Android adapter previously refused F_GETLK/F_SETLK/F_SETLKW. It now marshals
Android x86-64 flock to the native SDK structure, then explicitly converts SDK
musl's Linux-shaped flock to the Orbis kernel's BSD layout. Kernel commands are
11/12/13; lock types are read=1, unlock=2, write=3. Offsets and lengths remain
64-bit. GETLK writes back only on success; guest padding and errno survive.
Invalid types/whence, bad descriptors and null arguments fail explicitly.

The emulator patch widens the third fcntl argument to 64 bits and translates
kernel flock to actual host fcntl locks. It does not emulate success. The host
io test uses a second process: GETLK reports the conflicting owner and range,
SETLK fails, an adjacent range succeeds, and SETLKW resumes only after unlock.
The native guest tests noncontended read/write/unlock, offsets above 8 GiB,
canaries and invalid arguments. Cross-process contention is proven on the host
backend, not on physical PS4 or between separate emulated PS4 processes.

ABI reference: [FreeBSD 9 fcntl.h](https://raw.githubusercontent.com/freebsd/freebsd-src/releng/9.0/sys/sys/fcntl.h).
[SQLite's result codes](https://www.sqlite.org/rescode.html) identify 3850 as
SQLITE_IOERR_LOCK. The actual SDK headers and the vendored Bionic ABI determine
the two adapter layouts; the equal struct sizes do not imply equal field order.

## Verification and boundaries

The same expanded descriptor ELF fails on the metadata-only verifier in
`run-tw9huqa1` and passes with record locks in `run-wj9nuzt1`.
All 76 host tests pass; release build and 1,885 Rust tests pass (38 ignored).
The existing native integer-vertex GPU regression passes in `run-80h4bufd`.
Exact run/artifact/log hashes are in verification.json `sqlite_startup`.

Actual-client run `run-wlm8arc5` logs no SQLite or cache-database failure lines.
After emulator cleanup, read-only SQLite integrity_check returns `ok` and the
schema contains one table. The database is 4096 bytes with a 78312-byte WAL.
The final verifier repeat `run-pj3xwnnj` also has no SQLite/cache-database
failure lines, integrity `ok` and one table.
This proves database initialization beyond the previous zero-byte failure;
it does not prove all storage operations or crash durability.

The real client still creates its EGL context, rejects the advertised graphics
subset because it requires GLES3, and presents zero frames. Its bounded looper
observation completes, but finalization does not exit before the runner's
deadline: overall client_probe remains FAIL and cleanup is recorded separately.
Missing /proc memory data, unsupported native posix_fallocate, failed settings
notification and network operations also remain. No GL version spoofing or
client patch is used. No physical-console result is claimed.

Cordial's Linux MCP cannot attach to these standalone Orbis executables. The
existing isolated emulator runner and guest logs exercise the actual adapter;
no replacement control harness or binary disassembly was needed.

## Applying the verifier changes

Keep emulator corrections separate from the port. The two small patch files
under ports/orbis/emulator apply to the existing e3ce810 runtime-patched verifier:
first stat-links-after-runtime-e3ce810.patch, then
record-locks-after-stat-links-e3ce810.patch. They depend on the host metadata and
fcntl helpers from fd-errors-e3ce810.patch and are not standalone upstream
patches. Do not apply them blindly to the newer fork's different filesystem.
Local backups shadps4-before-stat-links and shadps4-before-record-locks preserve
the negative controls. No unrelated runtime patch is included in this change.
