# Process-isolated syscall compatibility policy

This is the host-tested policy core for a possible external Orbis ABI bridge.
It is not linked into the client. The separate fixture-only kernel adapter now
implements live routing for the complete resource sequence, but that v4 path
has not yet been physically executed.

`syscall_compat_translate.[ch]` now supplies the translation core for Linux
`openat`, `read`, `fstatfs`, `lseek` and `close`. It allocates process/token-bound
virtual Linux descriptors, calls an injected real-resource provider, returns
Linux failures as negative `-errno` values, and retires descriptors on close or
process removal. It does not supply procfs contents or install a kernel adapter.

`syscall_compat_resource.[ch]` supplies a concrete provider for bytes owned by a
real registered resource. It copies through injected process-memory operations,
implements read/seek/close, and writes the exact Linux x86-64 `statfs` layout
with its own `RBDX` resource type. It does not claim the resource is procfs.

The policy deliberately knows nothing about a title, binary, syscall number or
path. Activation requires all of the following to match exactly:

1. the firmware selected when the policy was initialised;
2. the previously observed owner of the dispatch point;
3. a positive process id; and
4. a non-zero per-process token, so pid reuse cannot inherit activation.

Only that process and token reach a compatibility handler. A handler which does
not recognise a request returns control to the previous owner exactly once.
Foreign processes, stale tokens and inactive policies bypass the handler and
also chain to the previous owner. If no previous owner exists the policy fails
closed with `ENOSYS` rather than claiming success.

This separation is important on the test console because ps4debug-NG owns
custom syscall entries 257 through 262. The offline adapter in
`../abi-bridge/ps4debug-ng-1.3.2.patch` retains and chains the ps4debug slot-257
owner and uses slot 263 only after validating its complete measured 9.60 shape.

## Verified in this increment

`syscall_compat_policy_test` checks firmware mismatch, owner mismatch, exact
process and token selection, handled dispatch, declined dispatch, foreign
process bypass, stale-token bypass and fail-closed behaviour. The official
`ps4-payload-dev/sdk` at commit
`573b4a0d0d5fa8695cfeee5f5e2f0447c550035d` also built successfully into an
isolated `/tmp` prefix with the installed LLVM 21 toolchain.

`syscall_compat_translate_test` checks the complete descriptor lifecycle and
composes the translator with the policy. Its foreign-process control reaches
the previous-owner callback exactly once and never enters translation. Host
tests pass and the same core cross-compiles with the OpenOrbis fixture.

`syscall_compat_resource_test` reads the real fixture bytes twice around a seek,
checks the 120-byte statfs layout and resource type, and verifies close/EBADF.

`syscall_compat_fixture` is a standalone executable, never part of the client.
On Orbis it reads `sceKernelGetSystemSwVersion`, derives a non-zero run token,
opts only its own pid into the policy and records handled, unknown and foreign
process cases in `/data/cordial-syscall-compat-fixture.log`. The requests are
synthetic policy messages rather than CPU syscalls; the fixture does not modify
the kernel dispatch table.

`package-syscall-compat-fixture.py` gives the fixture its own title id
`RBDX00901` and stages no APK, engine library, client settings or session data.
It exists separately from the Robdux client packages so installing or removing
the experiment cannot replace their executable.

The first packaged candidate was
`build/syscall-compat-fixture-002/Robdux-ABI-Fixture-0.01.pkg` (6,619,136 bytes,
SHA-256 `bec73c2e2e3ba1cf11cba945a1132f1950fbc4ff6ee079b74386f1fca840cac0`).
The local extraction check verified all five staged files and the packaged SFO.
A full FTP readback from
`/data/pkg/Robdux-ABI-Fixture-0.01.pkg` matched the local package byte for byte.
Installation and physical execution remain unverified.

That candidate was rejected as corrupt on physical hardware. Its staging did
not follow the complete OpenOrbis application layout: it omitted
`sce_sys/about/right.sprx`, `sce_module/libc.prx` and
`sce_module/libSceFios2.prx`. The extraction verifier could not detect that
because it only compared the package with the same incomplete staging tree.
Candidate 0.02 restores all three standard support files; a successful physical
install is still required before calling that correction verified.

Physical 0.02 installed and ran the complete fixture on firmware 9.60
(`0x09600011`). Its log reached `PASS` after the handled, unknown and foreign
process cases. The shell then displayed a crash because the minimal executable
returned from `main` instead of requesting the established system-service exit.
Candidate 0.03 calls `sceSystemServiceLoadExec("exit", NULL)` after closing the
successful log and waits rather than returning if that request unexpectedly
fails.

## Kernel adapter fixture physically verified

- Physical run 003 verified own-process raw-syscall routing, 108 foreign-owner
  calls, authenticated deactivate/reactivate, slot-257 restoration, and exact
  external restoration/readback of slot 263.
- V3 handles only the deterministic open request. Physical v4-r2 run 004
  reached `openat` and `fstatfs`, then disproved the slot-0 read design.
- No Linux filesystem is emulated. Syscall-number translation alone cannot make
  Linux `procfs` exist on Orbis, and this policy must not report invented state
  as a successful kernel result.
- The current repository rule against client hooking and integrity-check
  interception remains unchanged.

FreeBSD/Orbis handles syscall 0 as `SYSMUX` before consulting `sysent[0]`.
V5-r2 therefore makes the returned virtual descriptor 264. Linux syscall 0
selects wrapper slot 264 through the native multiplexer, consuming the
descriptor and leaving exactly buffer and length for the handler.

The next step is a bounded physical run of package 0.04 with v5-r2, including
foreign-owner traffic, exact data-slot restoration and external slot-263
readback. This remains a fixture test, not a client candidate. See
`../abi-bridge/README.md`.
