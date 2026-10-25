# Android binary scaling

`ldexp` is exported from the libc provider; `ldexpf` from libm. Wrappers preserve
both guest errno and the native errno value, including range cases. This follows
the inspected Bionic scaling implementation, not glibc's errno policy.

Primary source: Android Bionic revision
`731631f300090436d7f5df80d50b6275c8c60a93`,
[libm build definition](https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libm/Android.bp),
[s_scalbn.c](https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libm/upstream-freebsd/lib/msun/src/s_scalbn.c), and
[s_scalbnf.c](https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libm/upstream-freebsd/lib/msun/src/s_scalbnf.c).
The source files are retained for inspection under ignored build/math-scaling-source.
No implementation source was copied from them.

Orbis worker threads were observed with MXCSR 0x9ff5 after the earlier math
checks. Its DAZ/FTZ controls caused the native scaling of the minimum subnormal
back to one to return zero. The first numerical subnormal-output comparison
also hid the defect, because comparisons treated the subnormal as zero. Guest
checks now inspect bit patterns. The two wrappers temporarily clear DAZ/FTZ,
retain rounding direction and exception masks, then restore original controls
and merge sticky exception flags. No global native arithmetic mode is changed.

NDK tests run on four concurrent guest workers, checking normal values, minimum
subnormals, maximum finite values, signed zero, NaN, infinity, extreme integer
exponents, and independent native/guest errno values. Native controls separately
check all four rounding modes, overflow, inexact underflow, preserved preexisting
flags and restoration of native controls with DAZ/FTZ initially enabled.
Removing gradual-underflow handling fails the native control test.

This establishes these two entry points, not general Android floating-point
compatibility. Guest arithmetic outside these calls still needs an explicit
thread-entry floating-point policy; other libm wrappers have not been audited
under DAZ/FTZ. Android binary128 long double remains unsupported. The source
comparison is not a runtime test on a physical Android device or PS4.

The shared NDK fixture and native probe are used because Cordial MCP cannot
exercise these ABI calls before the client starts. Exact reports and source
hashes are recorded in verification.json.
