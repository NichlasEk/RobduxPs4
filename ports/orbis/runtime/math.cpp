#include <math.h>
#include <cerrno>
extern "C" int* cordial_guest_errno();

// Native musl math may report exceptions without setting errno. Implement the
// guest's domain/pole errno contract explicitly, and preserve the SDK's errno.
extern "C" double cordial_guest_log(double value) {
    const int saved = errno;
    double result = ::log(value);
    if (value == 0) *cordial_guest_errno() = 34; // Android ERANGE, including -0.
    else if (value < 0) *cordial_guest_errno() = 33; // Android EDOM; NaN is excluded.
    errno = saved;
    return result;
}
extern "C" float cordial_guest_logf(float value) {
    const int saved = errno;
    float result = ::logf(value);
    if (value == 0) *cordial_guest_errno() = 34;
    else if (value < 0) *cordial_guest_errno() = 33;
    errno = saved;
    return result;
}
