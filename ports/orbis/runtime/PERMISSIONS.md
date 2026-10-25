# Permission adapters

chmod and fchmod map Android's 32-bit mode to the common permission/special-bit
mask 07777. Orbis calls use the typed sceKernelChmod/sceKernelFchmod declarations
and translate kernel error codes; host calls use POSIX chmod/fchmod. Native errno
is preserved and success preserves guest errno. chmod resolves relative paths
through the shared initial-directory resolver. File-type bits cannot change the
object type through these APIs.

The NDK fixture checks invalid-fd EBADF, missing-path ENOENT, mode changes read
back through both stat and fstat, executable-access success/failure, a directory
mode change and restoration, and fchmod through a read-only open descriptor after
unlink. That final case also checks the retained file size. It requires actual
open-file semantics, not a mode registry indexed by filename. Replacing the
requested fchmod mode with a fixed 0600 fails the test; restoration passes.

The previous test emulator silently returned success from unresolved permission
functions. Its retained binary fails the same final Orbis/NDK artifacts. The
separate GPL patch now invokes host chmod/fchmod, rejects read-only mounts, and
exposes kernel/POSIX entry points with correct error domains. Path changes are
limited to host-backed mounts; unsupported backends/descriptors fail explicitly.
Windows permission mutation is unsupported.

Host-backed stat now reads actual modes, sizes, block counts, block size and
times; regular-file fstat reads them from the open descriptor, so unlink does
not invalidate metadata. Device/inode identities, link counts and non-host metadata remain incomplete;
the later identity patch also copies host UID/GID.
This replaces the old synthetic 0777 permission result only where a real host
stat source exists. Read-only-mount errors, ACLs, ownership changes, special bits,
multiple users, symlink races and physical PS4 remain unverified. The tests do
not establish denial of read/write access for every caller or privilege level.

Reports, matching hashes and controls are in verification.json:permissions.
The prepatch binary is build/emulator-fd-build/shadps4-before-chmod. Cordial MCP
cannot exercise this pre-client Orbis ABI. At this milestone client relocation stopped at fchown;
constructors, JNI_OnLoad and gameplay have not run.
