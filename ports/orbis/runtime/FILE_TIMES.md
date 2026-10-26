# File timestamps

The utime and utimes providers translate Android x86-64 records explicitly:
two signed 64-bit seconds for utime; two pairs of signed 64-bit seconds and
microseconds for utimes. Relative paths use Cordial's guest working directory.
Null timestamp pointers request current time. Invalid microseconds return
EINVAL without mutation; native errno is isolated from Android errno.

The installed SDK utime object calls utimensat, which returns ENOSYS in this
SDK. The adapter instead calls exported sceKernelUtimes with native timeval
records. Its signature/layout follows the public BSD timeval contract and the
SDK's related kernel time declarations; physical PS4 validation is outstanding.
The SDK archive is unchanged. Local audit objects are in build/utime-sdk-audit.
No proprietary client code was disassembled for this implementation.

The independent emulator registers sceKernelUtimes and applies host utimes to
mapped, writable host-backed paths. Read-only mounts return EROFS; unsupported
backends fail explicitly. Invalid microseconds are rejected. The existing
stat/fstat path reads actual filesystem metadata, making ignored writes visible.
Windows execution of this new emulator path is unsupported.

The API26 NDK fixture creates a file, writes a payload and reads back timestamps
through stat and fstat. It checks distinct access/modification times, post-2038
and negative seconds, zero nanoseconds for utime, exact microseconds for utimes,
input preservation, current-time bounds, unchanged payload, directory timestamps,
and ENOENT/EFAULT/EINVAL. Invalid microseconds on either timestamp leave metadata
unchanged. Success preserves guest errno, and the harness checks native errno.

Host controls replace each operation independently with a successful no-op.
The utime control fails the first timestamp readback at line 20/cases 0; the
utimes control fails precise readback at line 28/cases 3. Neither control is part
of the runtime provider. The host fixture uses a private temporary directory
and cleans it even on failure. Native tests use isolated emulator data roots.

Read-only mount rejection and symlink/permission/race edge cases are not yet
independently exercised for these new functions. Native emulator results do not
prove physical PS4 behavior, Roblox startup or gameplay. Current executed
reports and hashes are maintained in verification.json and HANDOFF.md.

Final verification: 62 host tests, 20 timestamp repetitions, both no-op controls,
native timestamp fixture plus repeat, client diagnostic, stdio, directories and
descriptors all pass. The last includes 20 lock readbacks. Exact artifacts and
cleanup are checked under native_file_times in verification.json. The client
now resolves utime/utimes and next refuses __open_2 before constructors/JNI_OnLoad.
