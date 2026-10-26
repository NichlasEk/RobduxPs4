# Binary32 finiteness and error function

The official client first failed relocation at finitef, then at erff once the
classification export was present. Both names now use the shared math provider.

finitef classifies the binary32 exponent using integer bits, returning exactly
one for finite values and zero for infinity/NaN. No floating-point comparison,
errno change or MXCSR modification is involved; signalling NaNs are classified
without raising invalid. The reference audit is the vendored Bionic libm source
upstream-freebsd/lib/msun/src/s_finitef.c (hash in verification.json).

The NDK fixture calls the actual imported function through a volatile function
pointer. Each of four workers checks both signs, all 256 exponents, five fraction
patterns including both NaN classes, all four rounding modes and both DAZ/FTZ
settings. All 81,920 calls must retain the exact seeded MXCSR and guest/native
errno. This covers representation classes, not every one of the 2^32 encodings.

The erff export uses the existing GradualUnderflow/errno wrapper, as erfcf does.
Bionic s_erff.c reports floating-point status, not errno. Native errno remains
private; rounding controls are preserved and new sticky status is merged.
Reference bits for nine finite inputs were generated locally by rounding host
math.erf to binary32; the fixture allows two ULP. Signed zero, both infinities,
NaN and positive/negative minimum subnormal outputs are checked separately.
Tests enable DAZ/FTZ before calling, so they exercise the adapter, not just the
host mathematical function. Neither correct rounding everywhere nor a complete
libm is claimed.

Native controls invert finitef classification and bypass erff's wrapper in
separate runs. Normal implementations are restored before final verification.
The reports, control results and artifact/source hashes are recorded in
verification.json finite_erf. Host and shadPS4 checks are separate from physical
PS4 qualification, which remains outstanding. Client relocation now reaches
ilogb; no constructors, JNI_OnLoad, game frames or gameplay were observed.

Standalone NDK/native probes are used because client relocation prevents the
MCP control surface from starting. No proprietary client code is bundled.
