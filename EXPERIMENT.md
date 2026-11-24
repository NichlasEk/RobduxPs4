# Orbis syscall compatibility experiment

## Purpose

This experiment evaluates whether a process-isolated Linux-to-Orbis ABI bridge
can coexist with the current Robdux architecture. It is a general compatibility
investigation for self-authored, explicitly opted-in programs.

## Motivation

Native Orbis and Linux use different syscall tables and error conventions even
though both execute x86-64 instructions. A raw Linux syscall instruction cannot
therefore be assumed to have Linux meaning on Orbis. The existing physical
diagnostic established that Linux-shaped syscall numbers collide with unrelated
Orbis operations and that Orbis reports errors using the carry flag and a
positive errno rather than Linux's negative `-errno` convention.

The compatibility experiment separates three questions:

1. Can a request be admitted for exactly one process and safely chained when it
   is unknown or belongs to another process?
2. Can a real raw syscall from a self-authored process later be intercepted and
   translated without corrupting the system or replacing another payload's
   handler?
3. What does an unmodified Linux-number syscall actually do on physical Orbis?

The first and third questions now have physical evidence. One-syscall
interception and rollback are physically verified; the complete resource
sequence is implemented in a new fixture candidate but is not yet physically
verified.

## Implemented components

- `ports/orbis/runtime/syscall_compat_policy.[ch]` implements the neutral policy
  core.
- `ports/orbis/runtime/syscall_compat_translate.[ch]` implements the
  host-tested Linux result convention and virtual descriptor lifecycle for
  `openat`, `read`, `fstatfs`, `lseek` and `close`. Resource access is supplied
  by callbacks; the core neither invents procfs data nor touches a kernel table.
- `ports/orbis/runtime/syscall_compat_resource.[ch]` exposes bytes owned by a
  real registered resource, performs process-aware copies, and reports its own
  `RBDX` filesystem type through the exact 120-byte Linux x86-64 `statfs`
  layout. It deliberately does not report Linux procfs magic.
- Activation requires an exact firmware value, expected dispatch owner,
  positive process id and non-zero per-process token.
- Requests from any other process or token bypass the compatibility handler.
- Unknown requests chain to the previous owner exactly once.
- Missing safe chaining fails closed with `ENOSYS`.
- No title id, game name, syscall number or filesystem path is embedded in the
  policy.
- `ports/orbis/runtime/syscall_compat_fixture.c` is a standalone synthetic
  fixture and is never linked into the client.
- `ports/orbis/package-syscall-compat-fixture.py` gives the fixture its own title
  id, `RBDX00901`, and stages no APK, engine library, client settings or session
  data.

## Verification

Host tests passed the policy, translator, real-resource and standalone-fixture
tests. The same
policy and fixture cross-compiled successfully with the installed OpenOrbis
toolchain.

The translator test passes the complete open/stat/read/seek/close lifecycle,
negative Linux `-errno` results, descriptor retirement and policy composition.
Its foreign-process control chains to the previous owner without calling the
translator. The translator and policy also cross-compile into the OpenOrbis
fixture target.

Physical candidate 0.01 was rejected as corrupt because its package omitted
the standard OpenOrbis files `sce_sys/about/right.sprx`,
`sce_module/libc.prx` and `sce_module/libSceFios2.prx`. The packaging script now
requires those files explicitly so the incomplete layout cannot recur.

Candidate 0.02 installed and ran on a physical PS4. The complete log is stored
at `build/syscall-compat-fixture-003/physical-cordial-syscall-compat-fixture.log`
with SHA-256
`2fd8fd3fa2b57a6d5c29eed043735fa67db7327c9318a7fa522bdff133651e0c`.
It recorded:

```text
FIRMWARE rc=0x0 version=0x09600011 text= 9.600.011
BEGIN pid=177 token_nonzero=1 owner_nonzero=1
OWN handled=1 next=0 value=42
UNKNOWN handled=2 next=1 value=1431194446
FOREIGN handled=2 next=2
PASS synthetic process isolation and owner chaining
```

This physically verifies firmware discovery, own-process admission, declined
request chaining and foreign-process isolation. The shell displayed a crash
afterwards because the minimal program returned from `main` after writing
`PASS`. The source now requests the established system-service exit instead;
that cosmetic correction has not been repackaged or physically tested because
it does not change the completed policy result.

Physical Robdux measurement candidate `1.08` executed Linux-shaped syscall 257
before loading `libroblox.so`. Its log reached the `RAW_SYSCALL begin` marker
but never recorded a return value. A fingerprinted debugger snapshot found its
only thread stopped at the instruction immediately after that syscall, inside
`raw_syscall_probe.cpp`, with the call originating from `main`. The live console
had ps4debug-NG 1.3.2 loaded; that payload owns custom syscall slots 257 through
262. Therefore this run proves that the Linux-shaped call collided with the
live dispatch owner and blocked rather than returning a Linux-compatible result.
It does not establish the behaviour of the original Orbis `lio_listio` entry.
The normal system-service close call then timed out and the process remained
present. Evidence is under `build/raw-syscall-108-physical/`. Do not launch
`1.08` again.

## What this does not prove

- The original policy fixture sends synthetic C structures. The separate kernel
  fixture does execute and intercept one real CPU `syscall` instruction, but
  only for its deterministic self-authored request.
- Physical run 003 verifies ps4debug-NG coexistence and bounded rollback for the
  one-syscall fixture adapter. V4 reached `openat` and `fstatfs` on hardware but
  disproved the slot-0 read design.
- The v4 resource bytes belong to the registered fixture process; no mapping or
  filesystem state is invented.
- No Linux filesystem has been emulated. Translating syscall numbers does not
  make Linux `procfs` exist on Orbis.
- This result does not demonstrate a change to Roblox behaviour or resolve the
  approximately 60-second `reason=304` disconnect.

## Prepared next experiment

The self-authored `RBDX00902` fixture opts in with a fresh token and executes
one benign raw syscall instruction. The pinned ps4debug-NG 1.3.2 patch captures
and chains its existing slot-257 owner, refuses to occupy slot 263 unless its
complete firmware-9.60 shape matches, and exposes authenticated deactivate,
reactivate and restore operations. The
physical run 003 demonstrated:

1. exact firmware and current-owner validation;
2. interception for the opted-in fixture process;
3. deterministic handling of one fixture operation;
4. exact single chaining for unknown operations and all foreign processes;
5. removal and independent readback of the original dispatch state; and
6. repeated physical runs with a disabled control.

The routing and rollback gate passed on physical firmware 9.60. The
original-state snapshot is preserved under
`build/sysent-owner-readback/clean-title-verified-2026-11-24T103422Z/`; the
procedure and hashes are in `ports/orbis/abi-bridge/README.md`. After the test,
slot 257 contains the ps4debug owner and slot 263 contains the stock kernel
entry. Emulator or offline build success is not physical-console proof.

V4-r2 separately wraps slots `0`, `3`, `8`, `138`, and `257` only for the
registered process and chains every other call to the captured owner. The
fixture executes the complete raw Linux-number sequence against its own real
resource bytes, then restores all five data slots; slot 263 remains an external
compare-before-write restoration after the fixture exits. The clean Ubuntu
24.04/GCC 13.3 build is
`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v4-r2.bin`, SHA-256
`ba3f1f4ed78ec184a0707e0c0e895e40433723bcb6093a742211813351996bf3`.
Package 0.03 SHA-256 is
`346a347996179d54d1eb3433d3e71c4965a445d52db96a33cdc63b6a1f2b8fbf`;
its full FTP readback matched.

Physical run 004 reached successful `openat` and `fstatfs`, then the fixture
exited at Linux syscall 0 before recording its first `read`. Slot 0 on
FreeBSD/Orbis is a machine-dependent syscall multiplexer (`SYSMUX`), so
`read(fd=4242, ...)` selected syscall 4242 instead of consulting `sysent[0]`.
The fixture had not reached authenticated rollback. A compare-twice recovery
restored slots `0`, `3`, `8`, `138`, `257`, and `263`; all six 48-byte writes
passed exact readback and the debugger remained healthy.

V5-r2 uses that ABI rule: `openat` returns virtual descriptor 264, and Linux
syscall 0 naturally multiplexes to wrapper slot 264. The multiplexer consumes
the descriptor, so slot 264 advertises exactly the two remaining arguments,
buffer and length. The clean payload is
`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v5-r2.bin`, SHA-256
`f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84`.
Package 0.04 is under `build/kernel-bridge-fixture-005/`, SHA-256
`035e5f3638a097b22e28a0f5e844462d68377e123c7426d0fdc137d299032d08`;
its full FTP readback matched. V5-r2 is not yet physically executed.

## Boundary


Honest extensions remain in scope: generic ABI translation for self-authored
programs, dynamic translation, process isolation, safe owner chaining,
diagnostics, rollback and compatibility with real resources exposed by Orbis.
The bridge must translate operations to real Orbis resources and report their
real results; client binary patching and fabricated resource answers are not
part of this experiment.
