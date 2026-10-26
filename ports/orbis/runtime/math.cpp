#include <math.h>
#include <cerrno>
#include <xmmintrin.h>
#include "math_abi.h"

namespace {
// PS4 worker threads inherit DAZ/FTZ. Android's default arithmetic requires
// gradual underflow for these operations. Preserve rounding and exception masks,
// and merge the operation's sticky status flags when restoring native controls.
struct GradualUnderflow {
    unsigned saved;
    GradualUnderflow():saved(_mm_getcsr()) { _mm_setcsr(saved & ~0x8040u); }
    ~GradualUnderflow() { _mm_setcsr(saved | (_mm_getcsr() & 0x3fu)); }
};
}
// Bionic's audited math implementations report floating-point exceptions, not
// synthetic guest errno. Native errno remains private even on glibc hosts.
namespace {
template<class T> T evaluate(T value, T (*function)(T)) {
    const int saved=errno;
    GradualUnderflow gradual;
    const T result=function(value);
    errno=saved;return result;
}
}
#define MATH_WRAPPER(name, type) \
extern "C" type cordial_guest_##name(type value) { \
    return evaluate<type>(value, &::name); \
}
#include "math_wrappers.inc"
#undef MATH_WRAPPER

#define MATH_BINARY(name, type) \
extern "C" type cordial_guest_##name(type numerator, type denominator) { \
    const int saved = errno; \
    GradualUnderflow gradual; \
    const type result = ::name(numerator, denominator); \
    errno = saved; \
    return result; \
}
#define MATH_QUOTIENT(name, type) \
extern "C" type cordial_guest_##name(type numerator, type denominator, int* quotient) { \
    static_assert(sizeof(int) == 4, "Android quotient output ABI"); \
    const int saved = errno; \
    GradualUnderflow gradual; \
    const type result = ::name(numerator, denominator, quotient); \
    errno = saved; \
    return result; \
}
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT

// Bionic builds ldexp in libc and aliases ldexpf to scalbnf in libm.
// Neither changes Android errno. Host glibc can set native errno on range
// errors, so keep the native value private as well. No long-double forwarding.
extern "C" double cordial_guest_ldexp(double value, int exponent) {
    const int saved=errno;
    GradualUnderflow gradual;
    const double result=::ldexp(value,exponent);
    errno=saved;return result;
}
extern "C" float cordial_guest_ldexpf(float value, int exponent) {
    const int saved=errno;
    GradualUnderflow gradual;
    const float result=::ldexpf(value,exponent);
    errno=saved;return result;
}

// Inspected Bionic implementations do not write errno, including infinity and
// hyperbolic overflow cases. Keep native errno private and preserve FP flags.
#define MATH_UNARY(name,type) \
extern "C" type cordial_guest_##name(type x) { \
    const int saved=errno; GradualUnderflow gradual; \
    const type value=::name(x); errno=saved; return value; \
}
#define MATH_TWOARG(name,type) \
extern "C" type cordial_guest_##name(type y,type x) { \
    const int saved=errno; GradualUnderflow gradual; \
    const type value=::name(y,x); errno=saved; return value; \
}
#define MATH_PAIR(name,type) \
extern "C" void cordial_guest_##name(type x,type* sine,type* cosine) { \
    const int saved=errno; GradualUnderflow gradual; \
    ::name(x,sine,cosine); errno=saved; \
}
#include "math_trig.inc"
#include "math_power.inc"
#undef MATH_UNARY
#undef MATH_TWOARG
#undef MATH_PAIR

// Bionic interprets a hexadecimal prefix (optional 0x) and retains the low
// 64 bits, including sign. Musl nan ignores the payload, so do not forward it.
extern "C" double cordial_guest_nan(const char* tag) {
    unsigned long long bits = 0;
    if (tag[0] == '0' && (tag[1] == 'x' || tag[1] == 'X')) tag += 2;
    for (; *tag; ++tag) {
        unsigned digit;
        if (*tag >= '0' && *tag <= '9') digit = *tag - '0';
        else if (*tag >= 'a' && *tag <= 'f') digit = *tag - 'a' + 10;
        else if (*tag >= 'A' && *tag <= 'F') digit = *tag - 'A' + 10;
        else break;
        bits = (bits << 4) | digit;
    }
    bits |= 0x7ff8000000000000ULL;
    double result;
    __builtin_memcpy(&result, &bits, sizeof(result));
    return result;
}

// Classify the representation: even signalling NaNs must not execute an FP
// comparison or raise invalid. DAZ/FTZ and native/guest errno remain untouched.
extern "C" int cordial_guest_finitef(float value) {
    unsigned bits;
    static_assert(sizeof(bits) == sizeof(value), "Android binary32 classification");
    __builtin_memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// Android's FP_ILOGB0 is -INT_MAX, not the host's usual INT_MIN. Bionic's
// integer implementation also leaves floating-point exception flags untouched.
extern "C" int cordial_guest_ilogb(double value) {
    unsigned long long bits;
    static_assert(sizeof(bits) == sizeof(value), "Android binary64 exponent ABI");
    __builtin_memcpy(&bits, &value, sizeof(bits));
    bits &= 0x7fffffffffffffffULL;
    unsigned exponent = static_cast<unsigned>(bits >> 52);
    if (exponent == 0x7ff) return 2147483647;
    if (exponent) return static_cast<int>(exponent) - 1023;
    if (!bits) return -2147483647;
    int result = -1074;
    while (bits >>= 1) ++result;
    return result;
}

static_assert(sizeof(long)==8 && sizeof(long long)==8,"Android integer rounding ABI");
#define INTEGER_ROUND(name,input,output) \
extern "C" output cordial_guest_##name(input value){ \
    const int saved=errno;GradualUnderflow gradual; \
    const output result=::name(value);errno=saved;return result; \
}
INTEGER_ROUND(lround,double,long)
INTEGER_ROUND(lroundf,float,long)
INTEGER_ROUND(llround,double,long long)
INTEGER_ROUND(llroundf,float,long long)
#undef INTEGER_ROUND
