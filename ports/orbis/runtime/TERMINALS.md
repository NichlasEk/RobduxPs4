# Terminal adapter prerequisite audit

The client now resolves tcgetattr and tcsetattr and actually stops at
socketpair in this terminal increment. The subsequent
[local-pair increment](SOCKETPAIRS.md) reaches **inet_pton**, before
constructors/JNI_OnLoad. The terminal provider is registered
in libc; Android TCGETS/TCSETS/TCSETSW/TCSETSF also route through it. This is not
client startup or physical-console proof.

## Native and host implementation

terminal_abi.h defines distinct 36-byte Android and candidate 44-byte BSD records.
On Linux the provider uses kernel TCGETS/TCSETS directly with the 36-byte record,
avoiding glibc's different public storage and baud constants. On Orbis it uses
BSD requests and explicit flag, character and numeric-speed translation.
Conversion failures preserve the caller's record; unsupported flags, partial
RTS/CTS modes, nonzero line discipline and unmapped active Android character
slots are rejected. BSD-only character slots are retained on update. Disabled
characters translate 0/255 except VMIN/VTIME. Separate input speed zero follows
the output speed in this contract. The public BSD layout is exercised in the
independent emulator; its physical-console ABI remains inferred.

The emulator opens real host PTY masters, grants/unlocks them and associates
slave names with live masters. Only those slave paths can be opened through this
PTY bridge. The device owns the host descriptor; closing it closes that endpoint.
Existing host-descriptor read/write/poll/fcntl paths serve both pipes and PTYs.
Native PTY validation and device-name ioctls use the public BSD
[PTY naming contract](https://github.com/freebsd/freebsd-src/blob/0d9d75b124880ee5a3aeb5c2af92a04340c02bef/lib/libc/stdlib/ptsname.c)
and [FIODGNAME record](https://github.com/freebsd/freebsd-src/blob/0d9d75b124880ee5a3aeb5c2af92a04340c02bef/sys/sys/filio.h).
These facilities are for the independent Linux emulator; their availability on a
physical PS4 has not been established.

The emulator translates the BSD record to its host libc termios separately,
using host flag, control-character and speed names. Get reads actual PTY state;
set applies actual host tcsetattr with NOW/DRAIN/FLUSH. Unsupported translations
fail explicitly. It does not return canned terminal records. The original
emulator and SDK archives are untouched. The initial native probe exposed missing
kernel ioctl dispatch, failed with ENOTTY and is retained under
build/terminals-native-first.log; the corrected probe then passed.

## Executed NDK checks

The API28 guest imports tcgetattr/tcsetattr and runs through Cordial's loader
against a real PTY on both host and native emulator. It verifies:

- Bounded get storage, EBADF/ENOTTY on invalid/file/pipe/socket descriptors,
  invalid set actions, guest errno and native errno isolation.
- Raw bidirectional bytes including CR/NL without output translation.
- Canonical input withheld until newline, and echo observed on the master.
- B9600/B115200 changes and readback, TCSANOW/TCSADRAIN/TCSAFLUSH calls,
  queued input actually removed by TCSAFLUSH, and original-record restoration.
- Direct Android TCGETS and all three TCSETS variants with VMIN changes,
  function-call readback, invalid descriptors and unsupported ordinary files.

Public BSD conversion vectors additionally cover reordered fields, differing
flags, control characters, disabled characters, separate input speed, preservation
of a BSD-only character, and rejected conversions without partial output. Vectors
do not by themselves establish terminal behaviour.

Two host controls retain real descriptor errors but either zero successful get
results or ignore successful sets. Both fail at settings readback (guest line 30).
A saved native emulator performs PTY allocation/get/error handling normally but
skips successful terminal sets; the identical NDK fixture fails at that readback.
The normal emulator is restored before final regression runs. This control
establishes that successful return codes alone do not pass the native fixture.

Final validation: all 50 native probes and terminal/ioctl repeats pass, together
with 59 host tests and 20 terminal repetitions. The native ignored-set and both
host controls fail at the intended readback. The reconciler checked exact eboot,
NDK library and emulator hashes, 20 descriptor readbacks and GPU readback mode2.
See verification.json under native_terminals for artifacts and reports. Drain timing under a blocked output queue, carrier/modem hardware,
physical baud rates, uncommon flags/disciplines, process groups, terminal signals,
PTY allocation races, concurrent read/modify/set and physical-console behaviour
remain unverified. Cordial MCP
is unavailable before client relocation, requiring the standalone NDK/native test.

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
measurement on a physical PS4. Before this increment the independent emulator accepted only
FIONREAD/FIONBIO/FIOCLEX/FIONCLEX in its descriptor ioctl bridge. Terminal requests
returned ENOTTY; the new real PTY bridge supplies the missing behaviour.

## Reproduce and continue

Fetch the pinned public `_termios.h` linked above, then run:

```
python3 ports/orbis/tools/audit-terminal-abi.py --bsd-header /path/to/_termios.h
```

The tool validates the reference hash. Without that optional argument it measures
only installed headers. SDK and NDK paths are overridable. This is an ABI audit,
not a replacement for behaviour tests. Cordial MCP cannot inspect this boundary
because the client has not completed relocation.

The terminal functions and four ioctl commands are now registered and exercised.
The local-pair increment advances to inet_pton. Extend terminal coverage when the
client requires additional flags or commands; do not silently drop unsupported
settings. The physical Orbis record and terminal-device availability remain
separate gates. No relevant termios entry was found in docs/traces.
