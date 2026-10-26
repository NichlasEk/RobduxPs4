# Android signal actions and callback contexts

The client diagnostic now registers sigaction, signal, sigemptyset, sigfillset,
sigaddset, sigdelset, sigismember, raise and sigaltstack. Its actual relocation
refusal advanced from sigaction to tcgetattr in this signal increment.
The subsequent [terminal increment](TERMINALS.md) reached socketpair; the [local-pair increment](SOCKETPAIRS.md) reaches
**inet_pton**, still
before constructors/JNI_OnLoad.
This is not client startup or physical PS4 evidence.

## Translation and explicit limits

signal_abi.h defines separate Android x86-64 action, stack, siginfo and context
records, with compile-time size/offset assertions. Siginfo storage is eight-byte
aligned; scratch contexts are sixteen-byte aligned so their embedded FP state
is also sixteen-byte aligned. The NDK fixture independently
asserts its installed header layouts. Equal total sizes never justify native
casts: the 32-byte action and 24-byte stack fields have different offsets.
Native Orbis context offsets follow the [validated emulator ABI](FAULTS.md);
the physical-console layout remains inferred.

The adapter translates common signal numbers, including Android USR1/USR2=10/12
versus raw Orbis 30/31, and Android BUS=7 versus Orbis 10. Signal 16 (STKFLT),
26 (the emulator's reserved sleep signal), 30 (PWR) and real-time signals are
explicitly unavailable. Unsupported action masks fail with Android ENOTSUP
before changing the handler or output. sigfillset itself correctly creates all
64 bits; that does not make an all-signal action mask supported.

**pthread_sigmask and sigprocmask are not exported by this increment.** Bionic's
reserved RT policy and complete native mapping require separate work. The
adapter must not silently truncate masks to its supported subset. Unrepresentable
native callback masks terminate with status 123; unrepresentable edited return
masks terminate with status 126 rather than silently resuming with a different
mask. These fatal validation paths are not exercised by the positive fixture.

Action flags map explicitly. signal() installs RESTART and returns the previous
logical callback; queries never expose a native trampoline or host restorer.
Explicit SA_RESTORER and unknown flags fail with ENOTSUP; an unused restorer
field is ignored. KILL/STOP bits are removed from action masks. This bounded
logical query contract differs from Bionic's automatic Linux restorer reporting;
Linux rt_sigreturn code cannot run as an Orbis restorer. KILL/STOP installation
and invalid numbers fail with EINVAL. Failed registration leaves output intact.

Handlers may have one argument or Android siginfo/context arguments. The adapter
translates the measured thread-directed number/code/pid fields and fault
number/code/address fields. It converts GPRs, saved masks, stack metadata and the
legacy FP payload; writeback uses the callback's FP pointer and restores the
measured PC/GPR/XMM0/MXCSR changes. Complete child/queue/timer siginfo, full x87,
AVX/AVX-512, segment-base edits, signal-frame unwinding and arbitrary context
validation remain unverified. The public native context is not exposed directly.

Registration retains immutable records until process exit to avoid asynchronous
reclamation. Logical dispositions and callable records are separate: switching
to DFL/IGN must not clear the callable record for a kernel delivery already
selected before that switch. A writer mutex serialises registrations. Concurrent registration
and delivery are not established atomic together. Registration from inside a
managed callback returns ENOTSUP; querying an owned action there uses its
published logical record without the registration mutex. Querying an unowned
action inside a callback also returns ENOTSUP. RESETHAND records remember that
delivery occurred, so subsequent logical queries show a default disposition.
Memory usage grows with registrations; this is not a general-purpose POSIX libc.

## Thread state and nonlocal returns

Guest errno/h_errno/error-text and callback-depth state now use a private native
pthread key, avoiding the guest key-registry lock in callbacks. Guest pthread
entry prepares this state before entering Android code. Signal registration
prepares the current thread as well. The trampoline only performs a non-allocating
lookup; an unprepared foreign thread terminates with status 127. An unknown
native signal or missing record terminates with status 124/125. These exceptional
paths need separate validation before supporting foreign callback threads.

The private jump buffer keeps its existing 88-byte size. Its mask metadata word
now also saves callback depth. siglongjmp restores that depth, whether escaping
a callback or returning to a checkpoint inside one. Only bit zero determines
whether the saved native mask is restored. The mask remains native bytes, not an
Android bitset. Native errno stays isolated while Android callbacks may change
their own errno normally; a jump does not restore an older errno value.

## Native zero-signal correction

The pinned public Bionic raise implementation delegates to tgkill, including
signal zero. The first draft incorrectly rejected zero; that assumption was
corrected before acceptance. The emulator also rejected raw pthread_kill(0) and
discarded errors returned by host pthread_kill. Its Linux path now performs the
real zero-signal thread check, returns mapped positive errors and preserves both
native error slots. Invalid numbers are rejected; reserved/unrepresentable host
signals return ENOTSUP. The SDK archive is unchanged.

The native mask fixture now checks zero, invalid positive/negative numbers and
errno isolation. The saved pre-zero emulator fails the identical final fixture.
The earlier partially completed full suite was stopped after this discovery;
its reports are historical, not substituted for the corrected final suite.

## NDK evidence and controls

signals_guest.c is compiled against NDK r30 API26 headers and libc import stubs.
It runs through the real Cordial loader on both the host and the native emulator:

- Set width/canaries, invalid numbers, handler install/query/replacement,
  signal()/raise(), ignored and reset dispositions, and zero-signal errno.
- Actual three-argument delivery, translated SI_TKILL/pid, and a second signal
  held pending by the first handler's action mask until that handler returns.
- Refused restorer/all-signal masks with unchanged output and disposition.
- siglongjmp out of a callback and to a checkpoint inside a callback; registration
  is usable again afterwards. Two prepared guest threads each raise 20 signals
  and verify independent errno values. Shared handler counters and the last-signal
  slot use atomic writes during this concurrent phase.
- Four own UD2 and four own bad-read faults, with normal/alternate stacks, actual
  PC/RAX/XMM0/MXCSR writeback, 128-byte red-zone endpoint sentinels, and saved-mask
  edits proven by queued USR2 delivery after the subsequent return unmasks it.
- A 128 KiB alternate stack, exact query layout, unsupported flag errors without
  output changes, 4 KiB boundary canaries and original-state restoration.

A host success-only sigaction control fails the handler query. A host callback
control retains return-PC changes but discards RAX/FP edits; it fails the actual
post-return readback with zero input-context errors. A saved native emulator
without RAX/FP copyback fails the same final NDK fixture at that readback. These
controls demonstrate why a returned zero or plausible context structure alone
is not acceptance. Cordial MCP is unavailable before client relocation, requiring
these standalone fixtures.

Final suite reports/hashes are reconciled in verification.json under
android_signal_actions: 49 native probes, three repeated probes, 58 host tests,
60 host repetitions, and two native/two host negative controls. Final targeted
reruns cover the final adapter and atomic NDK-fixture artifacts. No constructor,
login, gameplay, or physical-console result is claimed.

## Sources and next work

Public AOSP revision 731631f300090436d7f5df80d50b6275c8c60a93 was inspected;
implementation code was not copied. Its [signal wrappers](https://github.com/aosp-mirror/platform_bionic/blob/731631f300090436d7f5df80d50b6275c8c60a93/libc/bionic/signal.cpp),
[action conversion](https://github.com/aosp-mirror/platform_bionic/blob/731631f300090436d7f5df80d50b6275c8c60a93/libc/bionic/sigaction.cpp),
[reserved signals](https://github.com/aosp-mirror/platform_bionic/blob/731631f300090436d7f5df80d50b6275c8c60a93/libc/platform/bionic/reserved_signals.h)
and [raise](https://github.com/aosp-mirror/platform_bionic/blob/731631f300090436d7f5df80d50b6275c8c60a93/libc/bionic/raise.cpp)
are the audit sources. Local licensed snapshots are under build/android-signal-audit-*.

## Thread signal masks

pthread_sigmask is now exported with the established common-signal map. Android
BLOCK/UNBLOCK/SETMASK (0/1/2) translate to the native operations, including raw
Orbis numbers 1/2/3. Real pthread_sigmask changes only the calling thread. Null
input queries ignore how. SIGKILL/SIGSTOP bits are ignored, and the input is
captured before an aliased old-mask output can be written. Errors are positive
Android pthread error numbers; this provider does not set guest errno. Native
errno is preserved. Signal callbacks can still change guest errno legitimately.

Reserved/realtime and other signals excluded by the existing map remain explicitly
ENOTSUP. This is a bounded implementation, not complete Android signal-mask
compatibility. An old-mask query first checks representability before mutation;
actual old bits are returned from the modifying native call. Asynchronous native
mask changes between preflight and update are not proven: a later conversion
failure can report ENOTSUP after the native change. Invalid how/unsupported input
are rejected before changing the mask or old-mask output.

The NDK test blocks SIGUSR1, raises it while blocked, verifies that a child inherits
the mask, and lets the child unblock/reblock/deliver its own signals. The parent
keeps its pending signal until its own unblock. Three callbacks are checked, as
are mask queries, replacement, aliasing, uncatchable bits, errors and errno.
All existing fault/context/alternate-stack tests remain in the same fixture.
A no-op mask control fails guest line 145. Host tests and repeated native runs
validate delivery; no physical PS4 proof or complete RT bridge is claimed.

The official client now advances to missing prctl before constructors/JNI_OnLoad.
No actual Roblox invocation of pthread_sigmask has been observed; runtime behavior
is established by the NDK fixture.
