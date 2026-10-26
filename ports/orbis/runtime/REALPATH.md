# Guest realpath

The production provider resolves against the established guest working directory,
not the host process directory. It visits components using the ABI-correct lstat
adapter before folding dot/dot-dot, so missing/.. and file/.. are errors. Trailing
slashes require directories. Repeated separators collapse and the root remains
root. Output is copied only after success; null output requests allocated storage
compatible with guest free. Input/output aliasing is supported through local
strings. The Android path limit is 4096 bytes including the terminator, with a
40-link traversal bound and allocation failures reported as ENOMEM. Native errno
is restored independently of guest errno.

Host builds read relative/absolute symbolic links and resolve them before dot-dot.
The pinned OpenOrbis libc readlink implementation returns ENOSYS. Therefore native
realpath currently refuses any symbolic-link component with ENOSYS; it never
silently returns a lexical path through a link. Native symlink support remains
outstanding. The SDK realpath implementation is unsuitable here because it relies
on Linux O_PATH and /proc descriptor links. The new implementation does not use
that routine or change the SDK. Filesystem changes during traversal are not
atomic and have not been race-tested; invalid non-null memory is not fault-safe.

The API26 NDK fixture checks caller and allocated output, relative/absolute paths,
aliasing, separators/dots, missing/non-directory traversal, null/empty/long input,
output canaries, and errno isolation. Host tests include link/../.., dangling
links and a loop. Native tests assert the explicit symlink refusal. A wrong-path
control fails line 11. The separate emulator's lstat root and dot entries now
reuse its existing virtual-root stat metadata; they are not host filesystem
measurements or new synthetic success paths for realpath. Initial native tests
exposed the missing virtual-root lstat case.

The real client advances from realpath to pthread_sigmask during relocation.
Constructors/JNI_OnLoad have not run. No physical PS4 execution or gameplay is
established by these tests.
