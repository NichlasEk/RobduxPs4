# Guest working directory

OpenOrbis getcwd returns ENOSYS for ordinary requests; forwarding it cannot
provide Android working-directory semantics. The runtime therefore owns an
initial directory. Orbis defaults to its application mount /app0; host tests
snapshot the actual native getcwd. Bootstrap can instead select a canonical,
absolute existing directory with set_initial_guest_directory before the first
guest path call. The caller supplies a canonical path: this internal bootstrap
API is not a general chdir implementation. Configuration is one-shot and protected
by a mutex; subsequent attempts fail with EBUSY.

getcwd returns that directory with Android-sized buffers, EINVAL for a non-null
zero-sized buffer, ERANGE without modifying an insufficient buffer, and support
for allocated results when the buffer is null. Allocated results belong to the
native allocator and must be released through the exported libc free adapter.
That adapter preserves native and guest errno. Ownership across a client's own
private allocator has not been established.

open, access, mkdir, rmdir, unlink, rename and fopen use the same directory for
relative paths. Absolute and empty paths retain their native meaning. Dot and
symlink components are not folded lexically: doing so would change filesystem
traversal. The runtime does not change the host/native process directory.

The inspected client imports getcwd but neither chdir nor fchdir. Those calls
remain unavailable. Dynamic-loader search paths, Android asset-manager paths,
realpath/readlink and future path APIs still need individual integration;
stat now uses the shared directory (see STAT.md).
This milestone does not claim a complete POSIX filesystem. Directory rename or
removal after bootstrap, filesystem namespace races, allocation failure injection
and physical PS4 behavior are unverified.

The NDK descriptor fixture selects /data on Orbis and a private temporary directory
on the host, then compares absolute and relative file operations. It tests buffer
canaries, null-buffer allocation and free, empty-path errors, relative stdio and
rejection of reconfiguration. Removing relative-path resolution from fopen
causes the fixture to fail. Current host/native execution reports and artifact
hashes are recorded under working_directory in verification.json.

Cordial MCP cannot exercise the pre-client Orbis ABI; these are standalone NDK
and PS4 probes. Successful loader diagnostics do not mean client startup.
