# Android formatted input

The stdio provider exports sscanf/vsscanf, fscanf/vfscanf and scanf/vscanf.
It copies and validates the entire format before consuming input or assigning
any output. Native libc performs the supported byte-oriented conversions through
a va_copy. Android API21 __sF identities and API26 mutable stdin are translated
by the existing stream bridge. Native errno remains independent of guest errno.

Supported formats include ordinary signed/unsigned integers with hh/h/l/ll/j/z/t
lengths, float and double destinations, hexadecimal floats, pointers, characters,
strings, scansets, widths, suppression, literal percent and %n. Legacy D/O and q
are normalised. Unlike printf, Android scanf permits %n; it records consumed
characters without increasing the assignment count. Scansets retain leading ]
and ^ handling. Destination capacity remains the caller's scanf contract.

Android long double has a 113-bit significand; native extended80 has a different
representation. L formats are rejected with ENOTSUP before any assignment,
including preceding valid conversions. Wide strings/characters, allocation via
m, positional arguments, grouping and newer b/w formats are also unsupported.
Malformed formats return EINVAL; widths exceeding INT_MAX return EOVERFLOW.
This is not complete Bionic scanning or locale compatibility. Native pointer
spellings, out-of-range numeric conversions and incomplete floating prefixes
are not certified to match Bionic. No Roblox call formats were inferred from
proprietary implementation code.

EOF and matching failure are distinct from invalid formats. Empty input returns
EOF without replacing guest errno. Ordinary failed matching returns the assigned
prefix count, preserving unmatched destinations. The pinned SDK's numeric
scanner sets EINVAL for an ordinary mismatch (measured with native sscanf of
"x" as an integer); the adapter suppresses that incidental error only for a
validated format and a stream without a recorded read error. Real read errors
continue to propagate. Native errno is restored after every call.

## Stream errors and standard input

The SDK __toread object checks F_NORD (bit 4), sets F_ERR and returns -1 without
setting EBADF. The bridge normalises an otherwise unexplained EOF/error to EBADF
for that flag, or EIO otherwise, while holding the stream lock. The installed
SDK archive remains unchanged. This follows the same audited native FILE-boundary
approach as the existing output correction; no native FILE layout is exposed as
an Android structure.

glibc has the opposite write-only-stream gap: vfscanf sets EBADF but omits the
stream error indicator. The host path sets that indicator to match
[AOSP __srefill](https://github.com/aosp-mirror/platform_bionic/blob/main/libc/stdio/refill.c).
The supported format grammar and %n behaviour were checked against
[AOSP vfscanf](https://github.com/aosp-mirror/platform_bionic/blob/main/libc/stdio/vfscanf.cpp).
Native scalar sizes and the Android binary128 significand are asserted in the
implementation/NDK fixture.

The harness feeds the real native stdin object with ungetc and independently
checks the unconsumed delimiter. Both NDK versions use scanf, vscanf and explicit
stdin calls. API26 additionally replaces its mutable stdin slot with a real file.
This verifies stream routing and buffered input, not interactive console input.
The initial native harness attempted freopen; its SDK __dup3 path failed before
guest entry. That setup was replaced with standard pushback, consistent with
the earlier stdio fixture. No guest freopen implementation is claimed.

## Evidence

The API21 and API26 ELF fixtures check integer sizes/canaries, GP arguments
spilling to the stack, float/double writes, hexadecimal input, pointer values,
legacy formats, replaying one va_list, scansets, widths, suppression, %n lengths,
partial matching, EOF, unchanged rejected destinations, file position on format
rejection, read errors, standard stream routing and independent guest threads.
The host control that directly forwards L conversions fails the unchanged-output
assertion at guest line 50. Incremental native reports record the initial setup
failure, the SDK mismatch-errno failure and the subsequent passing fixtures.

Cordial MCP cannot reach this API while relocation still fails, so the real NDK
loader fixture is necessary. The final report reconciler checks executed eboot
and guest-library hashes. Earlier reports are retained only for byte-identical
artifacts running the same emulator. The actual client now refuses sigaction
before constructors/JNI_OnLoad; no login, gameplay or physical PS4 execution has
been demonstrated.


Final verification: seven affected/new native probes and a scan repeat pass.
The other 39 current reports have identical eboot/guest hashes and the same
emulator binary. All 55 host tests, 20 scan repetitions, Cargo release and 1885
active Rust tests pass (38 ignored). The descriptor probe again verifies all
20 locked-memory readbacks. The installed SDK and emulator are unchanged.
