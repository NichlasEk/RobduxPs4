# Robdux PS4 ABI bridge

This directory contains the firmware-9.60 kernel adapter experiment for Linux
raw syscall `257`.  It is a narrow coexistence layer, not a replacement syscall
table:

- ps4debug-NG keeps ownership of slots `257` through `262`;
- a registered target PID is routed through the Robdux wrapper only for the
  exact self-authored fixture shape;
- all foreign processes and unknown request shapes chain to ps4debug-NG's
  captured slot-257 handler;
- control slot `263` is installed only when its complete stock entry matches the
  measured 9.60 shape and call offset `kernel_base + 0x28bb50`;
- the registered PID and nonzero token can deactivate, reactivate, and restore
  the captured entries for slots `257` and `263`.

The physically verified v3 patch implements only the routing/rollback fixture.
The separate `ps4debug-ng-1.3.2-v4.patch` attempted a full fixture-owned
resource sequence for `openat`, `fstatfs`, `read`, `lseek`, and `close`. It uses
its own `RBDX` statfs type and does not claim that Orbis has procfs. Physical
run 004 disproved its slot-0 read routing. V5 uses the measured syscall-0
multiplexer semantics. None of these fixture results claims that the Roblox 304
disconnect is fixed.

## Pinned source and build

Apply `ps4debug-ng-1.3.2.patch` to upstream ps4debug-NG commit
`f941e2d31f83d5e1a3b64690a46787703498171a` (tag `1.3.2`).  The patch has been
checked with `git apply --check` against that exact commit.

The release build must use upstream's required Ubuntu 24.04 and GCC 13.3.0
environment:

```sh
git checkout --detach f941e2d31f83d5e1a3b64690a46787703498171a
git apply /absolute/path/to/ps4debug-ng-1.3.2.patch
./build.sh
```

A clean patched checkout was then built with upstream's script inside a
SHA-verified official Ubuntu Base 24.04 environment using GCC 13.3.0 and Clang
18.  The resulting payload is
`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v3.bin`, 3,172,944 bytes, SHA-256
`890077761eedc53a8f9469283717619c6024d65ab97419a8707263750fd3ec06`.
It must not be sent to the console until the physical fixture procedure below
reaches its load step.  The earlier Arch/GCC 13.4.1 diagnostic build remains
separate and must not be deployed.

## Read-only owner evidence

`ports/orbis/remote/read-sysent-owner.py` sends only version, process-list,
kernel-base, and kernel-read commands.  The title-verified clean snapshot is in
`build/sysent-owner-readback/clean-title-verified-2026-11-24T103422Z/`.

On firmware 9.60 with upstream ps4debug-NG 1.3.2 loaded:

- slot 257 was the ps4debug owner form (`sy_narg=8`, `sy_thrcnt=1`), SHA-256
  `a7dbf1adb644559a009cf43f58a8bef9438803a209d46f982cd0e5cb6b81920e`;
- slot 263 was the stock kernel entry (`sy_narg=0`, `sy_thrcnt=4`), SHA-256
  `28490eded6c89c644bd6e243a2253c136e8161c111ffd8813643756289b1245a`;
- Receiver `RMTT00001` was the only `eboot.bin`; no `RBDX00002` process ran;
- the snapshot records `writes_sent=0`.

## Physical fixture procedure

The self-authored package is
`build/kernel-bridge-fixture-002/Robdux-Kernel-Bridge-Fixture-0.02.pkg`,
6,619,136 bytes, SHA-256
`86b8d2eb92edc84ae6ef8987eaa1b5ac9233f9f3b0061cdafc16ee4a1ceae072`.
It contains no Roblox/client input.
Its full FTP readback from
`/data/pkg/Robdux-Kernel-Bridge-Fixture-0.02.pkg` matched the local SHA-256.

Do not load the custom payload over an already loaded ps4debug payload. Physical
run 003 used these bounded gates after a user-performed reboot:

1. Confirm that port 744 is closed and no previous debugger owner remains.
2. Load the exact bridge payload once and verify debugger identity and firmware:

   ```sh
   python3 ports/orbis/remote/load-abi-bridge.py \
     --payload build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v3.bin \
     --journal build/abi-bridge-physical/load.json
   ```

   The loader refuses to send when port 744 is already open, verifies the exact
   payload hash, and never performs an empty probe against BinLoader port 9090.

3. Read back slots 257 and 263 and compare them with the expected wrapper/control
   shapes before launching the fixture.
4. Launch title `RBDX00902`.  During its 15-second foreign-chain window, request
   the process list through ps4debug and require a normal response.
5. Require the fixture log to show register, own-route result `4242`, deactivate,
   reactivate, and restore success.
6. Read back slot 257, then restore slot 263 externally only after the fixture
   syscall has returned and the process has exited. Require exact readback of
   both entries.

The 0.02 package is FTP-verified, installed and physically tested with v3.

## Physical run 001 and ABI correction

The first physical run used the preserved v1 payload, SHA-256
`62b5e558e5fd8dfe7ee464e48860a45bc3eca951a1fcad3f6ad3944487db019a`.
Registration succeeded, and 186 foreign process-list calls chained without an
error. The fixture then blocked in its own raw syscall 257 before writing the
`OWN_OPENAT` line. Readback showed that both wrapper entries remained active,
so rollback had not run.

The cause was a measured ABI-layout error in the adapter: `flags` and `mode`
were declared as adjacent 32-bit members, while the Orbis syscall argument copy
uses one 64-bit slot per raw argument. The wrapper therefore read `mode` from
the upper half of the third slot instead of the fourth `r10` slot, declined the
fixture request, and chained it to ps4debug's process-list owner. Version v2
uses 64-bit slots for both fields. It builds cleanly in the pinned Ubuntu/GCC
environment.

Physical run 002 proved the corrected own-route and foreign chaining, but the
console shut down when the control syscall tried to restore its own active
slot 263 before returning. V3 therefore restores only slot 257 inside the
fixture syscall. After that call has returned and the fixture has exited, the
host restores stock slot 263 with one 48-byte compare-before-write operation.

## Physical run 003: routing and rollback verified

The exact tested pair is:

- payload `build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v3.bin`, SHA-256
  `890077761eedc53a8f9469283717619c6024d65ab97419a8707263750fd3ec06`;
- package `build/kernel-bridge-fixture-002/Robdux-Kernel-Bridge-Fixture-0.02.pkg`,
  SHA-256
  `86b8d2eb92edc84ae6ef8987eaa1b5ac9233f9f3b0061cdafc16ee4a1ceae072`.

On physical firmware 9.60, fixture PID 69 recorded:

```text
REGISTER carry=0 rax=0
OWN_OPENAT carry=0 rax=4242
DEACTIVATE carry=0 rax=0
REACTIVATE carry=0 rax=0
RESTORE_257 carry=0 rax=0
PASS owner route, foreign window, slot-257 restore, slot-263 host restore pending
```

During the active window, 108 foreign ps4debug process-list calls returned
without error. The monitor then made no debugger calls for eight seconds around
the restore, reconnected successfully, and confirmed that the fixture exited.
Readback showed slot 257 restored to the ps4debug owner, SHA-256
`5dab852b99e2cc1ed77f27dad1c25f2e07d335c846b19c8a64e87f346d69e571`.
`restore-abi-bridge-control.py` changed only slot 263, wrote exactly 48 bytes,
and verified stock readback SHA-256
`17f818253514c495d50f159311d0d992401ef13b0ff443ea55a3e9497ae073ad`;
slot 257 remained byte-identical.

This verifies the routing and rollback mechanism. It does not yet verify the
real Linux syscall sequence or a change in Roblox's 304 behaviour.

## V4-r2 prepared fixture

The v4-r2 adapter captures and wraps slots `0`, `3`, `8`, `138`, and `257` for
the registered process only. Registration binds both PID and the kernel process
object, avoiding inheritance after PID reuse. Unknown descriptors and every
foreign process chain to the exact captured owners. The fixture supplies real
source bytes from its own address space and checks the complete raw-number
sequence. Action 3 restores all five data slots; the host restores active
control slot 263 only after the syscall returns and the process exits.

Exact prepared artifacts:

- `build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v4-r2.bin`, 3,175,120 bytes,
  SHA-256 `ba3f1f4ed78ec184a0707e0c0e895e40433723bcb6093a742211813351996bf3`;
- `build/kernel-bridge-fixture-003/Robdux-Kernel-Bridge-Fixture-0.03.pkg`,
  6,619,136 bytes, SHA-256
  `346a347996179d54d1eb3433d3e71c4965a445d52db96a33cdc63b6a1f2b8fbf`.

The package's full FTP readback from
`/data/pkg/Robdux-Kernel-Bridge-Fixture-0.03.pkg` matched. A zero-write
preflight snapshot of all wrapped slots is under
`build/sysent-owner-readback/v4-preflight-2026-11-24/`.

Physical run 004 reached `openat` and `fstatfs`, then exited at Linux syscall 0.
FreeBSD/Orbis handles syscall 0 as the machine-dependent `SYSMUX` before table
lookup, so descriptor 4242 selected indirect syscall 4242 and the v4 slot-0
wrapper was unreachable. Exact compare-before-write recovery restored all six
active entries and verified every readback.

## V5-r2 prepared fixture

`ps4debug-ng-1.3.2-v5.patch` uses the native multiplexer rule. `openat` returns
virtual descriptor 264; Linux syscall 0 then selects wrapper slot 264 and leaves
buffer and length as the handler's two arguments. Slot 264 advertises exactly
two arguments. Unknown and foreign calls continue to chain, and authenticated
rollback restores slots `3`, `8`, `138`, `257`, and `264` before external
restoration of slot 263.

- payload `build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v5-r2.bin`, 3,175,152
  bytes, SHA-256
  `f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84`;
- package `build/kernel-bridge-fixture-005/Robdux-Kernel-Bridge-Fixture-0.04.pkg`,
  6,619,136 bytes, SHA-256
  `035e5f3638a097b22e28a0f5e844462d68377e123c7426d0fdc137d299032d08`.

The package's full FTP readback matched. Installation and physical v5-r2
execution remain pending and require a user-performed reboot before payload
load.
