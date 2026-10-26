# Terminal adapter prerequisite audit

The current client relocation refusal is still `tcgetattr`. Its imports include
`tcgetattr`, `tcsetattr` and `ioctl`. The new standalone terminal provider is
host-tested but not yet registered in client_probe. Neither terminal ioctl routing
nor native PTY integration is enabled yet. No new client or physical-console
milestone is claimed.

## Implemented host foundation

terminal_abi.h defines distinct 36-byte Android and candidate 44-byte BSD records.
On Linux the provider uses kernel TCGETS/TCSETS directly with the 36-byte record,
avoiding glibc's different public storage and baud constants. On Orbis the compiled
adapter uses candidate BSD requests and explicit flag, character and numeric-speed
translation. Native execution remains unverified. Conversion failures preserve
the caller's record; unsupported flags, partial RTS/CTS modes, nonzero line
discipline and unmapped active Android character slots are rejected. BSD-only
character slots are retained on update. Disabled characters translate 0/255 except
VMIN/VTIME. Separate input speed zero follows the output speed in this contract.
The public BSD source remains a reference, not physical-console ABI proof.

The API28 NDK guest really imports tcgetattr/tcsetattr and runs through Cordial's
loader against a real host PTY. It verifies:

- Bounded get storage, EBADF/ENOTTY on invalid/file/pipe/socket descriptors,
  invalid set actions, guest errno and native errno isolation.
- Raw bidirectional bytes including CR/NL without output translation.
- Canonical input withheld until newline, and echo observed on the master.
- B9600/B115200 changes and readback, TCSANOW/TCSADRAIN/TCSAFLUSH calls,
  queued input actually removed by TCSAFLUSH, and original-record restoration.

All 59 host tests pass; the final terminal fixture passes 20 repetitions. Controls
retain real descriptor errors but either zero successful get results or ignore
successful sets. Both fail at the real settings readback (guest line 29), rather
than merely at invalid-descriptor handling. These controls do not establish every
byte-flow assertion independently. Public BSD conversion vectors cover reordered
fields, differing flags, control characters, disabled characters, separate input
speed, preservation of a BSD-only character, and rejected conversions without
partial output. Those vectors are not a native terminal test.

Both OpenOrbis static adapter and NDK guest compile. No terminal emulator run has
been performed; previously verified native artifacts remain unchanged. Evidence
and hashes are under terminal_host_foundation in verification.json. Host logs are
build/terminals-host-tests.log, build/terminals-host-repeat.log and
build/terminals-host-controls.log. The separate provider is intentionally not
registered in the client until native execution and ioctl routing are verified.

## Measured incompatible layouts

The compiler-generated [inventory](terminal-abi-audit.json) comes from installed
NDK r30 API28, OpenOrbis and host headers plus a pinned public BSD reference.
It extracts integer constants from target object files without executing them.

| Property | Android x86-64 | Installed OpenOrbis headers | Host glibc 2.44 | FreeBSD 9 reference |
|---|---:|---:|---:|---:|
| struct bytes | 36 | 60 | 60 | 44 |
| c_cc offset/count | 17 / 19 | 17 / 32 | 17 / 32 | 16 / 20 |
| VINTR / VEOF | 0 / 4 | 0 / 4 | 0 / 4 | 8 / 0 |
| VMIN / VTIME | 6 / 5 | 6 / 5 | 6 / 5 | 16 / 17 |
| IXON | 1024 | 1024 | 1024 | 512 |
| ICANON | 2 | 2 | 2 | 256 |
| B9600 | 13 | 13 | 9600 | 9600 |

The host B9600 result is real: its current `bits/termios-baud.h` defines 9600U,
while `bits/termios.h` separately defines internal __B9600 as octal 15. Do not
assume host public speed constants are Android's encoded c_cflag bits. Likewise,
equal SDK and host structure sizes do not establish equal semantics.

The installed SDK archive's public tcgetattr object sends ioctl request 0x5401;
tcsetattr accepts actions 0..2 and sends 0x5402 + action. Its ioctl wrapper calls
_ioctl without translating the command or record. This was checked from the
SDK's own object files, not from the proprietary client. Archive SHA-256 remains
`dd3f25830490bc0aab6a87a1bce890a502e2ec874ac8c3169e37210c4e49aef7`.
Local disassembly is `build/terminal-sdk-audit/disassembly.txt`.

The [public FreeBSD reference](https://github.com/freebsd/freebsd-src/blob/0d9d75b124880ee5a3aeb5c2af92a04340c02bef/sys/sys/_termios.h)
and [ioctl definitions](https://github.com/freebsd/freebsd-src/blob/0d9d75b124880ee5a3aeb5c2af92a04340c02bef/sys/sys/ttycom.h)
use a 44-byte record, get request 0x402c7413 and set requests
0x802c7414/15/16. **INFERRED:** this is a candidate Orbis contract, not a
measurement on a physical PS4. The independent emulator currently accepts only
FIONREAD/FIONBIO/FIOCLEX/FIONCLEX in its descriptor ioctl bridge. Other commands
return ENOTTY; that cannot validate any terminal success path.

## Reproduce and continue

Fetch the pinned public `_termios.h` linked above, then run:

```
python3 ports/orbis/tools/audit-terminal-abi.py --bsd-header /path/to/_termios.h
```

The tool validates the reference hash. Without that optional argument it measures
only installed headers. SDK and NDK paths are overridable. This is an ABI audit,
not a replacement for behaviour tests. Cordial MCP cannot inspect this boundary
because the client has not completed relocation.

The separate records and initial converter are implemented. Continue validating
flags, character indices, disabled characters and encoded versus numeric speeds
explicitly. Preserve unsupported native fields during an update where possible;
reject unsupported guest semantics rather than silently dropping them. Account
for all three set actions and the matching Android ioctl commands, including
API26's inline termios wrappers. Use an API28+ NDK fixture for actual function
imports. Do not cast Android storage to the SDK's larger struct.

The host PTY checks above pass. Before registering the provider in the client,
an emulator PTY backend must expose its real
state and verify actual byte flow; canned records or universal success are not
acceptable. Repeat native runs and add a translation-disabled native control. The host controls
above are insufficient to establish BSD-to-Linux emulator translation.
The physical Orbis record, real terminal-device availability and console results
remain separate gates. No relevant termios entry was found in docs/traces.
