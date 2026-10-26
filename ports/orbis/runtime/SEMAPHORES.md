# Unnamed Android semaphores

sem_init, sem_destroy, sem_wait, sem_trywait and sem_post now use actual native
semaphores. Orbis uses sceKernelCreateSema/WaitSema/PollSema/SignalSema/DeleteSema;
the Linux host uses POSIX semaphores. The Android 16-byte, 4-byte-aligned storage
contains an opaque pointer and tag, copied without imposing native alignment.
Native state is allocated separately and released after successful destruction.
Reinitialization or destruction concurrent with use is outside the POSIX contract;
callers must synchronize lifetime. Cleared/destroyed handles return EINVAL.

Initial counts above INT_MAX fail with EINVAL. Process-shared initialization
returns ENOSYS without writing guest storage. Wait consumes one token and blocks
when none exists; trywait maps native empty/EBUSY to Android EAGAIN. Posting at
the configured maximum maps the Orbis backend's EINVAL to Android EOVERFLOW
(count 1 is valid). That mapping is emulator-verified, not physical-console proof.
No shadow count or fabricated wakeup is used. Guest/native errno are isolated.
sem_timedwait, sem_getvalue, named/process-shared semaphores, asynchronous signal
safety and cancellation semantics are not claimed by this increment.

The SDK's sem_* wrappers are not used: their ksem calling convention needs
separate auditing. The fully typed native kernel semaphore API avoids confusing
kernel IDs, native pointer handles and Android inline semaphore storage.

The NDK fixture checks a deliberately only-4-byte-aligned object with canaries,
failed-init retention, initial permits, empty trywait, maximum-count overflow,
destroy/recreate, 128 concurrent independent create/use/destroy cycles and a
four-consumer 512-token exchange. Before any post, no worker may complete;
a single post permits exactly one completion. A no-op wait fails the host
control. Native errno isolation and an independent raw kernel overflow check
are part of the probe. A successful fixture joins all workers before unloading.

The independent emulator needed two corrections: overflow checking must subtract
before comparing instead of evaluating INT_MAX+1 in signed arithmetic; the
kernel semaphore registry needs synchronized lookup/create/delete plus shared
ownership while waits are in flight. The latter prevents registry data races
and premature destruction of an object still used by a wait. Concurrent destruction
of a live Android semaphore remains outside this adapter's contract. The old
emulator fails the identical final overflow probe. No physical PS4 execution
is claimed. See verification.json for reports and exact binary/patch hashes.
