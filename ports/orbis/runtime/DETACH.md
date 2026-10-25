# Android detached threads

pthread_detach forwards the opaque native thread ID to scePthreadDetach on Orbis
and pthread_detach on the host. Native error returns are translated to Android
numbers. pthread_attr_setdetachstate now accepts both Android states (0 joinable,
1 detached), translating them to native constants. pthread_attr_getdetachstate
reads the real attribute and writes Android state only after success. Existing
attribute registry ownership and pthread_create argument-copy synchronization
are retained. The native pthread implementation owns stack/handle reclamation;
no synthetic success, guest reaper or shadow thread-ID registry is added.

The old blanket ENOTSUP for detached attributes was unnecessarily restrictive.
Neither POSIX joinable nor detached threads automatically pin the DSO containing
their start routine or key destructors. Applications must retain all such mappings
until execution and callbacks have ended. This change does not make arbitrary
concurrent dlclose safe. It does not implement pthread cancellation or prove
physical PS4 stack reclamation.

Reference: [POSIX pthread_detach](https://pubs.opengroup.org/onlinepubs/9699919799/functions/pthread_detach.html).
Only valid live handles are inspected. Double-detach, joining a detached thread,
and access after thread lifetime are not used as portable acceptance tests.

The NDK fixture covers parent detach, self detach, creation with detached
attributes and explicit pthread_exit. Workers remain alive behind a gate while
a native probe independently reads their actual detached state, then their
Android getattr/getdetachstate results are checked. Release is followed by four
TLS destructor notifications and errno checks. Canary bytes protect Android
attribute storage; invalid states and destroyed attributes are rejected without
writing output. A deliberately successful no-op detach must fail the native
state check. The fixture DSO and key are retained through process exit: a TLS
destructor notification alone is not proof that the native thread has finished.

The Cordial MCP cannot run before client relocation succeeds, so the real NDK
ELF fixture and standalone Orbis loader are required for these ABI checks.
Reports and repeated-run evidence are recorded in verification.json.
