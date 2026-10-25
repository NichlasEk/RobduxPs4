# Android remove and filesystem error handling

The descriptor provider now implements remove through its existing path policy,
native unlink/rmdir and errno translation. It first attempts unlink. On EISDIR
or EPERM it confirms a directory using the native no-follow lstat adapter before
trying rmdir. Orbis reports EPERM for directories, unlike Linux's EISDIR; the
installed SDK remove only retries EISDIR. An ordinary file's permission error
must retain its meaning, and a symlink target must not be removed.

The fallback retains the original unlink error if the metadata lookup fails or
identifies a non-directory. rmdir's actual error is otherwise reported. Success
preserves guest errno; every path preserves native errno. This is non-recursive
removal. Concurrent path replacement is not an atomic transaction: rmdir still
refuses a final symlink, but arbitrary rename/mount races are not tested.

The existing NDK descriptor fixture tests absolute and relative files, continued
reads from an open descriptor after unlink, empty directories, non-empty errors,
symlink chains, directory symlinks, dangling links and malformed/missing paths.
Targets remain present after removing their links. Native lstat independently
verifies the final owned fixture directory is absent. A host-only directory
permission test verifies EACCES, file retention and native errno preservation
under the current non-root user. Physical PS4 permission enforcement is untested.
Native fixtures use real host-backed links staged by the emulator runner, not
PS4-side symlink creation. The same lstat fixture manifest remains applicable.

The independent emulator patch catches host path-lookup filesystem exceptions
in unlink/rmdir and reports their error instead of terminating the emulator.
ENOTDIR now has an explicit host-to-Orbis mapping. Null/empty path validation
precedes strlen. A prepatch emulator is retained at
build/emulator-fd-build/shadps4-before-remove-path-errors; the final native
artifact fails there on a file used as an intermediate directory. Disabling the
adapter's directory retry fails the host test. Reports and hashes are recorded
in verification.json. The SDK and the sibling emulator are unchanged.
