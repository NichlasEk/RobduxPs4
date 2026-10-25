#include <math.h>
#include <cerrno>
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
