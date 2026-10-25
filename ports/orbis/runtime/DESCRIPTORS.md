# Descriptor adapter

Nineteen typed exports translate Android open flags to native constants, preserve
native errno, map reported native errors to Android errno, and keep 64-bit
sizes/offsets. Positive results preserve guest errno. Unknown open bits return
ENOTSUP; invalid access modes/negative positioned offsets/truncate lengths and
unsupported seek origins return EINVAL. O_DSYNC is conservatively mapped to
full O_SYNC, and Android O_LARGEFILE is redundant on this 64-bit target.

The NDK core test covers creation/exclusive failure, binary read/write and EOF,
independent pread/pwrite positions, zero-length calls, sparse offsets above
8GiB, shrinking, fsync calls, descriptor closure/errors, append/truncate,
fdopen/fclose ownership transfer, unknown flags, rename, mkdir/rmdir and
unlink errors, plus access existence/read/write/execute checks. A separate exact read-only-write error test requires EBADF.
Host tests pass; omitting O_APPEND translation fails the core fixture.

Native core passes twice in the separately corrected shadPS4 build; the exact
read-only EBADF test also passes. Nine affected existing probes pass separately
in the original emulator. Hash-matched reports are recorded in verification.json. The original
pinned emulator loses read-only write errno, recursively removes nonempty
directories via rmdir, returns successful unlink on nonexistent paths, and lacks the libkernel access
registration while its existing access implementation ignores permission mode.
The first corrected build also exposed missing ENOTEMPTY conversion in the
emulator; that conversion is included in the final patch. These failures are retained; the tests do not accept them as correct behavior.
getcwd and shared relative-path handling are described in PATHS.md.
See ../emulator/README.md and HANDOFF.md for exact build/report state.

Not yet established: physical-console semantics, concurrent descriptor lifecycle,
interrupted/partial I/O, symlink/no-follow rules, close-on-exec, general permission handling,
durable storage after fsync, and arbitrary descriptor types. stat/fstat have a separate typed table documented in STAT.md. lstat,
pipe and general mmap remain unavailable. Four fcntl commands are supplied as
documented in FCNTL.md. chmod/fchmod are documented in PERMISSIONS.md; the
fchown failure boundary is explicit in IDENTITY.md.
No descriptors are tracked in a synthetic registry, and no emulator-specific
success or guessed error is substituted into the production adapter. A native
failure without errno maps to EIO rather than inventing EBADF.

Cordial MCP cannot exercise this pre-client native ABI. Existing standalone
NDK/native probes supply evidence, with host/emulator/physical gates separate.
