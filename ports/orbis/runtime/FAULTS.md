# Native fault-context validation

This is a prerequisite for the Android signal adapter, not that adapter.
The official client still stops at unresolved sigaction before constructors or
JNI_OnLoad. No physical PS4 execution is established here.

## Dispatch and context

The independent Linux x86-64 emulator keeps Core::SignalHandler installed for
SEGV/BUS/ILL. Core's existing memory and instruction handlers run first. Only
when they decline does the new POSIX path consult an immutable guest action;
the existing fatal-diagnostic path remains when no guest callback handles it.
The SCE two-argument callback API remains separate and unsupported on this path.

Guest registration changes only Core's kernel RESTART bit, retaining its handler,
mask and alternate-stack policy. Guest masks are applied around callback delivery;
NODEFER omits the delivered signal unless the explicit action mask includes it.
RESETHAND clears the guest record before invoking the callback. It does not reset
the host's Core handler, including when Core handles a fault internally. Action
records remain immutable and alive until emulator shutdown, as for ordinary
signals; memory grows with registrations. Registration/delivery races and calls
to sigaction from inside a handler are not stress-tested or established safe.

Core receives faults on its alternate stack. For a guest action without ONSTACK,
when the interrupted stack was outside the alternate stack, a small assembly
trampoline calls the guest below the interrupted stack's 128-byte red zone.
It retains Core's stack pointer in a callee-saved register and restores it after
the callback. A guest with ONSTACK, or one already interrupted on the alternate
stack, uses the current frame. Signal-handler C++ exceptions are unsupported.

The context helper translates GPRs and the saved signal mask. It copies the
416-byte legacy FXSAVE payload into the raw Orbis record and back, retaining
Linux XSAVE metadata and extended state outside that payload. The measured
FP changes are XMM0 and MXCSR rounding bits. This does **not** establish arbitrary
x87/SIMD edits, initial-state XSAVE corner cases, AVX/AVX-512 state translation,
FS/GS bases, arbitrary flags/stack-pointer edits or kernel-style context validation.

Raw context offsets follow the public emulator record: mcontext at 64, RAX at
mcontext+56, R10 at +80, RIP at +160, RSP at +184 and FP state at +256. The public
stock ps4sdk header has a different FP-state size/alignment and no LBR fields.
These offsets are therefore **INFERRED for physical Orbis**, not independently
confirmed console layout. No proprietary implementation was inspected or copied.
Android and glibc context layouts also differ; see [SIGNALS.md](SIGNALS.md).

## Fixture and controls

signal_fault_probe contains its own assembly, not client instructions. It seeds
registers, XMM0 and two red-zone sentinels, then executes UD2 or a read from address
1. The handler verifies the signal, code, fault address, PC, stack alignment,
trap number, RAX/R10/RDI, signal masks and XMM0. It edits the return PC, RAX/R10,
XMM0, MXCSR and saved signal mask. Assembly after the fault records actual values
observed after return; main checks those values and both red-zone sentinels.

For both ILL and SEGV, five configurations cover normal/alternate stacks,
NODEFER, RESETHAND query and reinstallation after reset. The alternate allocation
is 128 KiB with 4 KiB canary regions. A handler-local address verifies which stack
actually ran the callback; both canary regions are checked after every fault.
Original actions, mask and alternate stack are restored on successful completion.
Repeated or unknown-PC callbacks terminate the fixture instead of looping forever.

The saved pre-context emulator refuses the first fault-action query with native
ENOTSUP. A second saved emulator includes dispatch/context conversion but omits
RAX and FP copyback while retaining return-PC writeback. With the identical final
guest executable, it reaches the handler with all input checks passing, then fails
because the observed RAX/XMM0/MXCSR retain their original values. Separate host
builds omitting FP or GPR edits also fail their distinct readbacks.

Cordial MCP cannot attach before client relocation, so standalone fixtures are
necessary. All 48 final native probes and fault/action repeats pass; both saved
emulator controls fail with identical final guest artifacts. All 57 host tests
and 60 signal/mask/action/fault repetitions pass; two host writeback controls
fail. Reports and executed hashes are reconciled in `../verification.json`,
including 20 descriptor lock readbacks and graphics mode 2. Rust source is
unchanged, retaining the prior 1885 passing tests (38 ignored).
These tests establish ILL and SEGV recovery in the independent emulator. BUS,
nested fault delivery, registration concurrency and real-console recovery remain
unverified. Fault-signal RESTART and ignore/default delivery are not separately
exercised here; ordinary-signal restart/ignore/default have their own fixture.

## Next

Implement the Android-facing signal records, number/mask/flag translation,
callback and context conversion with a real NDK fixture, then register the
provider in the actual client diagnostic. The inspected client imports sigaction,
signal, sigfillset, pthread_sigmask, raise, sigaltstack and sigemptyset. Audit
Bionic's reserved real-time signals before implementing all-signal mask operations;
do not silently discard an unrepresentable mask or export success-only handlers.
