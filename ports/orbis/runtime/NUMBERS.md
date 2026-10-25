# Android text-to-number conversion

The base libc provider exports atoi, atol, atoll, atof, strtol, strtoll, strtoul,
strtoull, strtof and strtod. Four integer _l symbols accept the historical ABI;
like Android they ignore the locale parameter. Current NDK headers rename those
calls to ordinary symbols, so the fixture additionally imports each _l spelling
explicitly to test old client binaries.

Integer conversion uses an allocation-free ASCII parser for bases 2..36 and base
zero. It recognises signs, whitespace, octal/hexadecimal and current Bionic binary
prefixes. Magnitude arithmetic checks the signed/unsigned limit before every
multiply/add, keeps scanning digits after overflow, saturates and sets Android
ERANGE. No conversion keeps endptr at the original input and preserves guest
errno. Invalid bases report EINVAL and set endptr to the input. The ordinary
integer convenience functions follow the strtol/strtoll route; atoi narrows the
64-bit result to int, as Bionic does. This does not define portable C behaviour
for applications relying on atoi overflow.

Float/double conversion uses native libc with a private end pointer and saved
native errno. The SDK's empty-conversion EINVAL is suppressed when no character
was consumed. Range errors are translated to the guest errno cell. Parsing is
validated in the runtime's initial C locale; arbitrary native locale changes,
NaN payloads and exhaustive correctly-rounded/subnormal cases are not verified.
Binary128 strtold/strtold_l are not exported and must not be mapped to extended80.

The NDK fixture checks integers and endpoint positions at signed/unsigned limits,
overflow, signs, prefixes, invalid bases, absent digits and all bases 2..36. A
separate encoder generates 1,400 deterministic unsigned values; signed positive,
signed negative and unsigned negative conversions are checked too. Float tests
cover exact decimal/hex values, incomplete exponents, signed zero, NaN/infinity,
overflow and severe underflow. Native errno isolation is checked independently.
Disabling integer ERANGE propagation makes the host test fail.

The behaviour reference is AOSP [strtol.cpp](https://android.googlesource.com/platform/bionic/+/main/libc/bionic/strtol.cpp)
and [atof.cpp](https://android.googlesource.com/platform/bionic/+/main/libc/bionic/atof.cpp),
inspected on 2026-10-25, plus the installed NDK r30 stdlib.h declarations. The
adapter is local code; AOSP sources are retained only in the ignored build folder
for comparison. This is ABI bring-up through the real Bionic loader, before
Cordial MCP or the Roblox client is available. It does not prove client startup.
