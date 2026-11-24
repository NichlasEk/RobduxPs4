# Raw Linux-number syscall diagnostic

`client-raw-syscall-probe` enables a one-shot, measurement-only diagnostic at
native Orbis startup, before `libroblox.so` is loaded. Packaging adds it only
with `package-client.py --raw-syscall-probe`.

The probe records the raw `RAX` value and carry flag for:

1. Linux-shaped `openat(AT_FDCWD, "/proc/self/maps", O_RDONLY, 0)` using number
   257, which the installed Orbis syscall table names `lio_listio`.
2. Linux-shaped `fstatfs(raw_rax_from_step_1, buffer)` using number 138, which
   Orbis names `utimes`.
3. Orbis's actual `openat` number 499 against the same path, as the procfs
   existence control.

It does not patch or inspect the client, translate a syscall, or create a
`/proc/self/maps` file. It deliberately stops before the subsequent Linux
`read`, `lseek`, and `close` numbers, whose Orbis collisions are unnecessary
and could have unrelated effects.

Results are written near the start of `/data/cordial-client-probe.log` as
`RAW_SYSCALL` records. A FreeBSD/Orbis error is represented by `carry=1` and a
positive errno in `rax_signed`; `linux_error=0` shows that unmodified Linux raw
syscall error detection would not recognise that positive value as `-errno`.
Only a physical-console run establishes native Orbis behaviour; shadPS4 output
is emulator evidence and must be labelled separately.

## Physical result and retirement

On firmware 9.60, candidate `1.08` wrote the begin marker and then blocked in
the first call, syscall 257. A fingerprinted debugger snapshot placed the only
thread at the instruction immediately following that syscall in
`raw_syscall_probe.cpp`; no result line was written. A normal app-close request
timed out and the process remained present. ps4debug-NG 1.3.2 was loaded and
owns custom syscall slots 257 through 262, so this demonstrates collision with
the live dispatch owner. It does not establish how the original Orbis
`lio_listio` entry would behave.

Do not run this diagnostic again. It is retired: the physical result is already
captured, and repeating it only recreates the blocked process. Future raw-call
work belongs in the standalone opted-in fixture behind an external bridge.
