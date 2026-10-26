# Bionic/OpenBSD gdtoa binary128 parser

Source: https://android.googlesource.com/platform/bionic/+/8880cab65/libc/upstream-openbsd/lib/libc/gdtoa/
Retrieved 2026-10-26. Original file hashes are in source-hashes.json; the original
David M. Gay / Lucent permissive licence is retained in each source file.
Bionic's libc/bionic/strtold.cpp at the same revision calls strtorQ on LP64.

Port changes: prefix internal symbols with cordial_q_ to isolate this copy from
SDK gdtoa; provide little-endian IEEE arithmetic configuration and binary128 NaN
words; replace OpenBSD visibility/prototype annotation macros with no-ops.
Compile with -fno-strict-aliasing and without fast-math. USE_LOCALE is disabled:
Android's supported locales all have the C decimal point. Algorithms are retained.
The C++ adapter serialises complete calls, protecting private freelists, cached
powers and hex initialisation. No shared internal cache is accessed outside it.

strtorQ writes four 32-bit words directly. The wrapper returns those bits in the
binary128 register ABI using __float128 and memcpy; it does no native long-double
conversion. Rounding is selected explicitly from the caller's SSE MXCSR;
intermediate double arithmetic runs nearest with gradual underflow. Original MXCSR controls and sticky flags are restored, with final
inexact/underflow/overflow merged. The x87 environment is untouched; hardware
trapping behaviour is not established. Native SDK fegetround/__fesetround are
no-ops in this installation, so the wrapper never calls those functions. Native errno stays private; range failure maps to Android ERANGE, and
allocation failure maps to ENOMEM with the end pointer reset to input. Allocation
failure testing covers the initial bigint allocation, not every internal failure.

The host-only generate-quad-parse.c uses GNU libquadmath as an independent oracle
for 320 fixed decimal/rounding vectors (GCC 16.2.1). It is not a runtime dependency. NDK tests
also cover exact low mantissa bits, subnormals, end pointers, invalid syntax,
range errors, four threads and injected allocation failure. The negative control
clears the lowest mantissa bit. See verification.json for executed evidence.
