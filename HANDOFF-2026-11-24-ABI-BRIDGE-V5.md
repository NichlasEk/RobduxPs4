# ABI bridge v5 restart handoff — 2026-11-24

## Objective

`PROJECT_GOAL.md` is the current project objective. The project is open to ABI
bridges, emulation and CPU architecture translation when measurements support
them. The current v5 work is a native Android/Linux-to-Orbis syscall bridge.

## Current physical console state

Physical v4 run 004 ended during the first Linux-number `read`. Fixture 0.03
did not reach its authenticated rollback. The host recovery tool then compared
the complete v4-r2 wrapper layout twice and restored six 48-byte sysent entries
in this order: `0`, `3`, `8`, `138`, `257`, `263`. Every write passed immediate
exact readback.

The PS4 is now in standard ps4debug-NG state:

- slots `0`, `3`, `8`, `138`, `263`, and `264` have firmware-9.60 stock shapes;
- slot `257` has the ps4debug process-list owner;
- debugger identity and process listing work;
- no `RBDX00902` fixture process remains;
- no Robdux bridge payload is active.

Evidence:

- partial fixture log:
  `build/abi-bridge-physical/fixture-run-004/robdux-kernel-bridge-fixture.log`,
  SHA-256 `0061500da9c3486d283c1552b03f20189d0c4147d124ceb1b464f1fc9b04f5b8`;
- exact recovery journal:
  `build/abi-bridge-physical/fixture-run-004/recovery.json`;
- final read-only snapshots:
  `build/abi-bridge-physical/fixture-run-004/post-recovery-sysents/` and
  `build/abi-bridge-physical/fixture-run-004/post-recovery-with-264/`.

Do not retry payload v4-r2 or fixture 0.03.

## Measured v4 result

The fixture log reached:

```text
BEGIN pid=68 token_nonzero=1
REGISTER carry=0 rax=0
OWN_OPENAT carry=0 rax=4242
OWN_FSTATFS carry=0 rax=0
```

FreeBSD/Orbis syscall 0 is the machine-dependent syscall multiplexer. It
consumes the first argument as an indirect syscall number before normal sysent
lookup. Linux `read(fd=4242, ...)` therefore selected syscall 4242 and never
reached the v4 slot-0 wrapper.

V5-r2 returns virtual descriptor `264`. Linux syscall 0 then selects wrapper
slot 264. The descriptor is consumed by the multiplexer, so slot 264 advertises
exactly two remaining arguments: output buffer and length. The other fixture
operations use slots `257` (`openat`), `138` (`fstatfs`), `8` (`lseek`) and `3`
(`close`).

## Exact v5-r2 artifacts

Payload:

`build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v5-r2.bin`

- size: `3,175,152` bytes
- SHA-256: `f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84`
- patch: `ports/orbis/abi-bridge/ps4debug-ng-1.3.2-v5.patch`
- source: ps4debug-NG 1.3.2 commit
  `f941e2d31f83d5e1a3b64690a46787703498171a`
- build environment: official Ubuntu Base 24.04, GCC 13.3.0

Fixture package:

`build/kernel-bridge-fixture-005/Robdux-Kernel-Bridge-Fixture-0.04.pkg`

- size: `6,619,136` bytes
- SHA-256: `035e5f3638a097b22e28a0f5e844462d68377e123c7426d0fdc137d299032d08`
- uploaded to `/data/pkg/Robdux-Kernel-Bridge-Fixture-0.04.pkg`
- full FTP readback matched
- installation has not yet been verified

Four host syscall-compatibility tests pass. The v5 patch applies cleanly to the
pinned upstream commit. Python tools compile and `git diff --check` passes.
V5-r2 has not been loaded or run physically.

## Continuation after computer restart

1. Read `AGENTS.md`, `PROJECT_GOAL.md`, this file, and
   `ports/orbis/abi-bridge/README.md`.
2. Verify the exact payload and package hashes above. Preserve and use those
   artifacts; do not silently substitute a rebuild.
3. Install package 0.04 from `/data/pkg/`.
4. The user reboots the PS4 and starts jailbreak/BinLoader. Do not reboot it
   remotely. Do not load standard ps4debug first.
5. Require port 744 closed, then load v5-r2 once:

   ```sh
   python3 ports/orbis/remote/load-abi-bridge.py \
     --payload build/ps4debug-ng-1.3.2-robdux-bridge-fw960-v5-r2.bin \
     --journal build/abi-bridge-physical/v5-r2-load-001.json
   ```

6. Read sysents before fixture launch. Require wrappers in slots `3`, `8`,
   `138`, `257`, `263`, and `264`; slot 264 must have `sy_narg=2`. Slot 0 must
   remain stock.
7. Launch only fixture 0.04. Exercise foreign process-list calls during its
   15-second window, then leave the debugger quiet around restoration.
8. Fetch `/data/robdux-kernel-bridge-fixture.log`. Success requires register,
   openat=264, fstatfs, prefix read, lseek, full read, close, deactivate,
   reactivate and data-slot restore lines.
9. After fixture exit, run `restore-abi-bridge-control.py`; it validates slots
   `0/3/8/138/257/264` and restores only slot 263.
10. If fixture exit occurs before rollback, use
    `recover-abi-bridge-after-fixture-crash.py`. It is pinned to the complete
    v5-r2 wrapper layout and refuses any other layout.

No Roblox client package has used this bridge yet. The standalone v5 sequence
and exact rollback are the next gate before client integration.
