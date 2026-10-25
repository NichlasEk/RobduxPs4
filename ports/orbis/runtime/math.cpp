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
