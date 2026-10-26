# Native signal validation and remaining Android bridge

The Android sigaction import is **not implemented yet**. Client relocation still
stops there before constructors/JNI_OnLoad. This increment establishes a native
validation path and corrects signal-mask constants used by the existing jump
adapter; it does not claim working Roblox exception handling.

## ABI findings

The NDK x86-64 sigaction is 32 bytes: flags at 0, handler at 8, mask at 16,
restorer at 24. Raw Orbis is also 32 bytes but has handler at 0, flags at 8 and
a 16-byte mask at 12. Equal total size is not compatibility. Android signal
numbers also differ: USR1/USR2 are 10/12, versus Orbis 30/31.

An owned compile-only layout fixture against the installed NDK r30 (30.0.16248370), API21 headers
and host glibc measures the following x86-64 differences. This is a header-layout
check, not execution or physical PS4 evidence:

| Record / offset | Android | Host glibc |
| --- | ---: | ---: |
| sizeof(sigaction) | 32 | 152 |
| sizeof(sigset_t) | 8 | 128 |
| sizeof(ucontext_t) | 816 | 968 |
| ucontext signal mask offset | 296 | 296 |
| ucontext embedded FP state offset | 304 | 424 |
| sizeof(mcontext_t) / FP pointer offset | 256 / 184 | 256 / 184 |
| sizeof(FP state) / XMM offset | 512 / 160 | 512 / 160 |

The shared offsets do not permit casting the whole context between platforms.
The fixture and outputs are `build/signal-context-layout.c`,
`build/{android,host}-signal-context-layout.s` and
`build/signal-context-layout-results.txt`.

OpenOrbis headers retain Linux-valued SA flags and SIG_BLOCK/UNBLOCK/SETMASK.
Its sigaction archive member only forwards to the raw import; it does not
translate those flags. The public
[ps4sdk signal header](https://github.com/ps4dev/ps4sdk/blob/master/include/sys/signal.h)
uses BSD mask operations 1/2/3 and action flags ONSTACK=1, RESTART=2,
RESETHAND=4, NOCLDSTOP=8, NODEFER=16, NOCLDWAIT=32 and SIGINFO=64.
The installed SDK archive remains unchanged. **INFERRED:** these raw constants
are the physical-console contract; hardware execution remains unverified.

The previous native mask probe only proved a round trip against an emulator
that also used Linux operation numbers. Its SDK SIGUSR1 macro was 10, which is
raw Orbis BUS, not USR1. native_signals.h now owns the explicit Orbis operation
numbers and USR numbers. sigsetjmp/siglongjmp capture/restore and their fixture
use it; cordial_jump now receives CORDIAL_ORBIS when cross-compiled. With the
corrected emulator and the missing target definition, the NDK jump test failed
at case 32. Adding that definition makes the runtime use raw SETMASK=3.

## Independent Linux emulator path

The baseline native action fixture installs a handler and queries twice without
changing it. The original independent emulator returns the handler once and
null next: posix_sigaction updated its handler table even for a query. It also
returned Linux SA_RESTORER (0x04000000) in the raw PS4 flags. The old common
callback invokes SCE's two-argument exception signature instead of POSIX's
three-argument siginfo signature.

The Linux validation patch now translates BSD flags, maintains non-mutating
queries, uses actual native sigaction/pthread_kill, and distinguishes one-argument
handlers, three-argument handlers, SIG_IGN and SIG_DFL. Native masks are applied
by the host kernel. Callback records are immutable and read through lock-free
atomic pointers; registration uses a mutex outside handlers. Published records
are retained until emulator shutdown to avoid reclaiming an in-flight handler.
Memory therefore grows with registrations in this validation implementation;
concurrent registration/delivery semantics have not been stress-tested.

The independent raw pthread_sigmask path translates BSD operations and returns
positive errors without changing errno; sigprocmask now performs that operation
and reports failures through errno instead of returning stubbed success. Output
masks are untouched on failure. Android mask APIs are not exported by this work.

The action path deliberately refuses fault signals SEGV/BUS/ILL, HLE-reserved
signals, real-time/unsupported numbers and emulator-owned handlers. It preserves
Core's memory/illegal-instruction dispatcher. The SCE two-argument install/remove
API is explicitly unsupported in this Linux validation path until its callback
and context chain is implemented separately. The original user emulator is
untouched. This patch is a port-validation tool, not a general shadPS4 release.

Only tested siginfo fields (thread-directed signal number, code and sender pid)
are established here. General register/context translation exists in the
emulator helper but is **unverified**, as are FP/SIMD state, arbitrary siginfo
payloads, fault recovery and concurrent delivery. The alternate-stack scope
measured separately below does not establish fault-context translation.
Do not pass that raw structure to Android or equate it with Android ucontext.

## What is measured

signal_action_probe uses raw Orbis records/constants in its PS4 executable and
native POSIX records on the host. It verifies repeated queries, replacement and
old handlers, exact BSD flags, mask membership during delivery, NODEFER,
SIG_IGN/default, reset-after-delivery and actual SIGINFO callback data. A delayed
thread interrupts a blocking pipe read: without RESTART it returns EINTR; with
RESTART it receives the subsequently written byte. It restores the original
handler before process exit. Signal-handler code avoids allocation and logging.

signal_probe additionally checks two distinct mask bits, replacement versus
union, unblock, sigprocmask visibility, invalid-operation errors, untouched
output and exact restoration. jump_probe verifies the real NDK jump/save-mask
path against those native operations. Host repetitions and final native reports
are recorded separately. The saved pre-change emulator is retained as a negative
control for both action queries and mask operations with the final fixtures.
Cordial MCP is unavailable before relocation, requiring these standalone probes.

Signal-mask/action milestone validation: all 47 native probes, three signal/action/jump repeats and
two expected failures against the saved pre-change emulator were reconciled
against the exact executed artifact hashes. All 56 host tests, 60 host signal/
action/jump repetitions and 1885 Rust tests passed (38 ignored). See
`../verification.json` for report paths and hashes. No physical PS4 test occurred.

## Alternate-stack validation

The Linux backend previously increased the supplied stack size to its own
minimum plus 4096, without any evidence that the guest allocated that much
memory. It also ORed query flags into uninitialised caller output and wrote
output on failure. The saved pre-change emulator fails the final fixture's
query into dirty output at line 134, using the same executable as the corrected
backend. No out-of-bounds signal delivery is attempted in the negative control.

The corrected Linux path passes the exact pointer and size to the host kernel,
rejects unknown flags with EINVAL, and copies a fully initialised output record
only on success. Handler-accessible query/disable operations do not log or
allocate. Raw Orbis stack records are 24 bytes with pointer/size/flags at 0/8/16;
ONSTACK is 1 and DISABLE is 4. Physical-console behaviour remains **INFERRED**.

The expanded signal_action_probe measures:

- Queries replace dirty output flags; invalid flags and a one-byte stack fail
  without changing output or the active stack.
- An 8192-byte stack keeps exactly that size when installed and queried. No
  signal is delivered on this small stack.
- A separate 128 KiB range receives actual SA_ONSTACK delivery. A handler-local
  variable lies in that range; querying inside the handler reports SS_ONSTACK,
  the exact pointer and size. Disabling while executing there fails with EPERM.
- Both 4 KiB canary regions remain unchanged. The stack becomes inactive after
  return, disabling succeeds outside the handler, and the original native stack
  is restored before freeing the allocation.

The minimum accepted size is the Linux host kernel's rule, not proof of Orbis's
minimum. This work does not export Android sigaltstack, implement fault recovery,
or prove alternate-stack exhaustion, nesting or arbitrary context writeback.
All 47 native probes and one action repeat pass with the final emulator and
fixture. The saved pre-change emulator fails the identical final fixture.
All 56 host tests and 20 action repetitions pass. Exact artifact hashes and
reports are reconciled in `../verification.json` under native_alternate_stack.
The unchanged Rust source retains the prior 1885 passing tests (38 ignored).

## Next work

Preserve the Core fault dispatcher while adding POSIX fault delivery and actual
register writeback tests (for example a fixture-owned fault instruction with a
handler-controlled return PC). Verify FP/context and fault delivery on both normal and alternate stacks
before translating Android siginfo/ucontext and exporting sigaction. The existing
native mask and action successes are prerequisites, not Android signal support.
