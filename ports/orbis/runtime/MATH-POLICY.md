# Correction: Android math error policy

The original ten logarithm/inverse-domain wrappers and four remainder wrappers
injected guest EDOM or ERANGE for invalid arguments and poles. This was based
on a generic POSIX-style expectation, not the Android implementation. The old
passing tests demonstrated our chosen behavior. They did not demonstrate Bionic
compatibility. The injection has been removed.

The audited Bionic revision 731631f300090436d7f5df80d50b6275c8c60a93 uses FreeBSD
sources for log10/log10f, asin/asinf, acos/acosf, fmod/fmodf, remainderf and remquof.
These implementations do not set errno. Its log/logf/log2/log2f implementations
come from arm-optimized-routines. Android.bp at reviewed revision
d7c644304e83c9bb92ede58c9c204d55f8157817 builds that library with WANT_ERRNO=0;
the math_err.c helpers therefore return values without modifying errno. NDK r30
also advertises MATH_ERREXCEPT. The declaration alone is not the source audit.
Primary build links are in TRIG.md; audited files/hashes are recorded in
verification.json and ignored build/math-policy-source. No source was copied.

All fourteen wrappers now preserve both the guest cell and the native errno
value. Native libm provides the numerical result and floating-point exceptions.
Scoped gradual underflow prevents native DAZ/FTZ controls from treating valid
minimum-subnormal inputs as zero. Native controls are restored and sticky status
flags retained. This is not a complete guest-thread floating-point environment.

The independent NDK guest asserts its error-reporting declaration and checks
normal/domain/pole/NaN/infinity cases with unchanged sentinels on four workers.
Native checks independently verify invalid-operation for all fourteen functions
and divide-by-zero for all six logarithms. Subnormal tests use bit comparisons
for asin/fmod/remainder/remquo, exact log2 values and finite log/log10 outputs.
Restoring the old guest EDOM injection is a negative control and must fail.
General rounding, signaling NaNs and physical Android parity remain unverified.

# IPv6 unspecified address data

The libc provider exports in6addr_any as sixteen read-only zero bytes aligned
to four bytes. The NDK fixture asserts struct in6_addr size/alignment, imports
the object through the real loader, copies it with canaries, checks all sixteen
bytes and applies IN6_IS_ADDR_UNSPECIFIED. A nonzero first byte fails the control.
The native sockaddr/socket ABI is not used and no networking support is implied.
The official client now reaches exp during relocation; no constructors ran.

Cordial MCP cannot exercise these APIs before client startup. The existing
NDK/native harness supplies this evidence; host, emulator and physical PS4
remain separate gates.

# Android nan payload constructor

`nan` constructs binary64 directly using integer operations: optional 0x/0X,
hexadecimal digits up to the first invalid character, low 64 bits on overflow,
then OR with 0x7ff8000000000000. The retained sign bit is intentional. Empty or
non-hexadecimal prefixes produce the canonical positive quiet NaN. Null tags
are outside the C contract. No errno, floating operation, or native NaN parser
is involved. `nanf` and binary128 `nanl` are not newly exported.

This matches the audited Bionic implementation's payload rules:
https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libm/upstream-freebsd/lib/msun/src/s_nan.c
The SDK musl nan instead ignores its argument. The implementation here uses a
forward unsigned accumulator; no upstream source was copied.

The NDK fixture calls through a volatile function pointer and verifies eleven
exact bit patterns under four MXCSR rounding modes, with sticky flags already
set and the complete MXCSR unchanged. Four existing errno workers also run
these checks, retaining their guest/native errno sentinels. The negative control
substitutes a canonical NaN for every payload and fails worker result 281.
These are binary/ABI and MXCSR checks, not physical Android/PS4 execution or a
complete x87 floating-environment audit. Cordial MCP cannot inspect this API
while the real client still fails relocation before startup.
