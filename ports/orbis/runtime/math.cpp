#include <math.h>
#include <cerrno>
#include <xmmintrin.h>
#include "math_abi.h"
extern "C" int* cordial_guest_errno();

// Native musl math may report exceptions without setting errno. Implement the
// guest's domain/pole errno contract explicitly, and preserve the SDK's errno.
namespace {
enum class Domain { Positive, Unit };
template<class T> T evaluate(T value, T (*function)(T), Domain domain) {
    const int saved = errno;
    const T result = function(value);
    // Ordered comparisons deliberately exclude quiet NaN. Both signs of zero
    // are poles for logarithms, while asin/acos accept their closed interval.
    if (domain == Domain::Positive) {
        if (value == 0) *cordial_guest_errno() = 34; // Android ERANGE.
        else if (value < 0) *cordial_guest_errno() = 33; // Android EDOM.
    } else if (value < -1 || value > 1) {
        *cordial_guest_errno() = 33;
    }
    errno = saved;
    return result;
}
}
#define MATH_WRAPPER(name, type, domain) \
extern "C" type cordial_guest_##name(type value) { \
    return evaluate<type>(value, &::name, Domain::domain); \
}
#include "math_wrappers.inc"
#undef MATH_WRAPPER

namespace {
template<class T> void remainder_error(T numerator, T denominator) {
    // Quiet NaNs propagate without turning the other operand into a domain
    // error. A finite numerator divided by infinity has a valid remainder.
    if (!__builtin_isnan(numerator) && !__builtin_isnan(denominator) &&
        (__builtin_isinf(numerator) || denominator == 0))
        *cordial_guest_errno() = 33;
}
}
#define MATH_BINARY(name, type) \
extern "C" type cordial_guest_##name(type numerator, type denominator) { \
    const int saved = errno; \
    const type result = ::name(numerator, denominator); \
    remainder_error(numerator, denominator); \
    errno = saved; \
    return result; \
}
#define MATH_QUOTIENT(name, type) \
extern "C" type cordial_guest_##name(type numerator, type denominator, int* quotient) { \
    static_assert(sizeof(int) == 4, "Android quotient output ABI"); \
    const int saved = errno; \
    const type result = ::name(numerator, denominator, quotient); \
    remainder_error(numerator, denominator); \
    errno = saved; \
    return result; \
}
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT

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
#define MATH_TRIG_UNARY(name,type) \
extern "C" type cordial_guest_##name(type x) { \
    const int saved=errno; GradualUnderflow gradual; \
    const type value=::name(x); errno=saved; return value; \
}
#define MATH_TRIG_BINARY(name,type) \
extern "C" type cordial_guest_##name(type y,type x) { \
    const int saved=errno; GradualUnderflow gradual; \
    const type value=::name(y,x); errno=saved; return value; \
}
#define MATH_TRIG_PAIR(name,type) \
extern "C" void cordial_guest_##name(type x,type* sine,type* cosine) { \
    const int saved=errno; GradualUnderflow gradual; \
    ::name(x,sine,cosine); errno=saved; \
}
#include "math_trig.inc"
#undef MATH_TRIG_UNARY
#undef MATH_TRIG_BINARY
#undef MATH_TRIG_PAIR
