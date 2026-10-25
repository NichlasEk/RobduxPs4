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
