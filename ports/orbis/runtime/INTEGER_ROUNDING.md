# Integer-returning rounding functions

lround/lroundf/llround/llroundf now forward through the math adapter with pinned
64-bit long/long-long return types. Native errno is preserved and Android errno
is untouched, matching the NDK exception-based math contract. The existing
GradualUnderflow guard restores FP control bits and retains sticky exceptions.

Independent NDK calls use volatile function pointers so compiler builtins cannot
hide missing imports. Tests cover signs, positive/negative halfway cases, zero,
large integers, INT64_MIN and the largest in-range float/double inputs under all
four MXCSR rounding modes. Infinity, NaN and 2^63 must raise invalid; their
integer results are unspecified and are not asserted. FP controls and errno
must survive. The tests intentionally do not claim exact Bionic invalid return
values or a general Android fenv implementation.

A temporary all-zero implementation is rejected at fixture 731. Host and native
reports are recorded in verification.json. This increment does not forward
Android binary128 powl/fmal to the incompatible native long-double ABI.
MCP cannot attach before client relocation; these checks use NDK fixtures
through the real Bionic loader. Physical PS4 and gameplay remain unverified.
