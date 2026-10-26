# Android 32-bit wide memory

Six exports implement wmemchr, wmemcmp, wmemcpy, wmemmove, wmemset and wcslen.
They operate on signed 32-bit wchar_t code units. Search/count functions include
embedded zeros when their explicit length permits it; only wcslen stops at zero.
Comparison uses signed ordering without subtracting values that could overflow.
Copy/move use byte-memory primitives with checked element-to-byte conversion;
set/search/length are local loops. Invalid counts whose byte size cannot fit
size_t abort instead of silently wrapping. This is not locale collation or a
multibyte/UTF encoding conversion implementation.

A critical SDK mismatch was observed: headers make local sizeof(wchar_t)==4,
but the installed libc.a wcslen/wmemchr/wmemcmp objects use 16-bit loads and
2-byte strides. Direct forwarding failed the real NDK/native length fixture.
The replacement does not call any native wide libc function. Its source is
compiled with -fno-builtin to prevent loop lowering back to an incompatible
wide libc call. The original SDK remains unchanged. Do not use header sizeof
alone to approve future wide/locale wrappers from this archive.

The NDK fixture checks supplementary-plane values, embedded zero, INT_MIN/-1/
INT_MAX signed comparisons, return-pointer identities, both overlap directions,
zero counts and destination canaries. Guest and native errno remain unchanged.
A byte-string-length substitution fails the host control. The first native
forwarding failure is retained as evidence of the binary ABI mismatch. Compiler
object imports are audited to contain no native wcs*/wmem* reference.

Standalone NDK/Orbis probes are used because the real client cannot reach the
Cordial MCP before relocation succeeds. See verification.json for exact reports.
Physical PS4 execution remains unverified. The separate UTF-8, Unicode and locale
adapters are described in TEXT_LOCALE.md.
