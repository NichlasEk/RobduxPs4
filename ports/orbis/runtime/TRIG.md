# Trigonometric and hyperbolic provider

Eighteen client-imported entry points are implemented through native libm:
atan/atanf, atan2/atan2f, sin/sinf, cos/cosf, tan/tanf, sincos/sincosf,
sinh/sinhf, cosh/coshf and tanh/tanhf. The paired functions write two outputs
through independently compiled NDK declarations. No success stub is involved.

Each wrapper preserves guest and native errno, temporarily enables gradual
underflow, and restores native MXCSR controls while retaining sticky flags.
The same scoped mechanism was introduced for binary scaling (SCALING.md).
Native checks observe invalid-operation from sin(infinity), overflow/inexact
from coshf(1000), preservation of a previous flag and unchanged controls.

## Android source policy

Bionic revision 731631f300090436d7f5df80d50b6275c8c60a93 includes the reviewed
FreeBSD implementations in libm/Android.bp; they do not write errno. The three
float sine/cosine implementations come from arm-optimized-routines rather than
that source directory. Android's build at revision
d7c644304e83c9bb92ede58c9c204d55f8157817 sets WANT_ERRNO=0 for that library.
These implementations are portable routines, not an ARM-only execution path.

Primary build definitions:
[Bionic libm](https://android.googlesource.com/platform/bionic/+/731631f300090436d7f5df80d50b6275c8c60a93/libm/Android.bp) and
[optimized routines](https://android.googlesource.com/platform/external/arm-optimized-routines/+/d7c644304e83c9bb92ede58c9c204d55f8157817/Android.bp).
Reviewed files are retained under ignored build/math-trig-source and their
hashes are recorded in verification.json. No implementation was copied.
This is source-based policy, not a measurement on a physical Android device.

The older log/inverse-domain/remainder wrappers deliberately inject EDOM/ERANGE.
Their previous tests validate that implemented policy, not agreement with an
Android runtime. NDK r30 advertises math_errhandling=MATH_ERREXCEPT; source
review here exposes a policy inconsistency requiring a separate correction/audit.
Do not treat the older errno tests as proof of full Bionic math compatibility.

## Tests and limits

The NDK fixture runs on four guest workers and checks known positive/negative
values, quadrants, signed zeros, minimum subnormal bit patterns, NaNs, infinities,
hyperbolic overflow and both sincos outputs with surrounding canaries. Android
and native errno stay independent. Swapping atan2 arguments fails case 350;
swapping sincos outputs fails case 359.

Reference values were computed with mpmath 1.3.0 at 100 decimal digits, independent
of native libm. Inputs are 0.5, binary64(1e20), and binary32(1e20), the last of
which is exactly 100000002004087734272. The vectors allow absolute errors of
2e-15 for double and 2e-6 for float. This tests those vectors, not a global ULP
bound or correctly-rounded transcendental functions for every rounding mode.
The fixture uses integer bit comparisons for subnormals so native DAZ does not
hide a zero result. Signaling NaNs, all rounding directions and the complete
floating-point environment remain unverified.

The existing standalone NDK/native harness is necessary because Cordial MCP
cannot exercise these functions before client startup. Host, emulator and
physical hardware remain separate gates. Client relocation now reaches the
missing in6addr_any data symbol; constructors and JNI_OnLoad have not run.
