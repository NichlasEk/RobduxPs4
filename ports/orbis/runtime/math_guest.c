#include <math.h>
#include <stdint.h>
_Static_assert(sizeof(float) == 4 && sizeof(double) == 8, "Android floating ABI");
_Static_assert(sizeof(long double) == 16 && __LDBL_MANT_DIG__ == 113,
               "Android long double cannot use the native Orbis ABI");

int cordial_math_test(void) {
    if (ceilf(1.25f) != 2 || ceilf(-1.25f) != -1 ||
        floorf(1.25f) != 1 || floorf(-1.25f) != -2) return 1;
    if (round(2.5) != 3 || round(-2.5) != -3 || round(2.49) != 2) return 2;
    struct { uint32_t left; int exponent; uint32_t right; } e = {123, 0, 456};
    if (frexp(12.0, &e.exponent) != .75 || e.exponent != 4 ||
        frexpf(-.125f, &e.exponent) != -.5f || e.exponent != -2 ||
        e.left != 123 || e.right != 456) return 3;
    struct { uint64_t left; double integral; uint64_t right; } d = {123, 0, 456};
    struct { uint32_t left; float integral; uint32_t right; } f = {123, 0, 456};
    if (modf(-12.75, &d.integral) != -.75 || d.integral != -12 ||
        modff(12.75f, &f.integral) != .75f || f.integral != 12 ||
        d.left != 123 || d.right != 456 || f.left != 123 || f.right != 456) return 4;
    if (!__builtin_signbit(ceilf(-0.0f)) || !__builtin_signbit(floorf(-0.0f)) ||
        !__builtin_signbit(round(-0.0)) || !__builtin_signbit(frexp(-0.0, &e.exponent)) ||
        !__builtin_signbit(frexpf(-0.0f, &e.exponent)) ||
        !__builtin_signbit(modf(-0.0, &d.integral)) || !__builtin_signbit(d.integral) ||
        !__builtin_signbit(modff(-0.0f, &f.integral)) || !__builtin_signbit(f.integral)) return 5;
    if (!__builtin_isinf(ceilf(INFINITY)) || !__builtin_isinf(floorf(INFINITY)) ||
        !__builtin_isinf(round(INFINITY)) || !__builtin_isinf(frexp(INFINITY, &e.exponent)) ||
        !__builtin_isinf(frexpf(INFINITY, &e.exponent)) ||
        modf(INFINITY, &d.integral) != 0 || !__builtin_isinf(d.integral) ||
        modff(INFINITY, &f.integral) != 0 || !__builtin_isinf(f.integral)) return 6;
    if (!__builtin_isnan(ceilf(NAN)) || !__builtin_isnan(floorf(NAN)) ||
        !__builtin_isnan(round(NAN)) || !__builtin_isnan(frexp(NAN, &e.exponent)) ||
        !__builtin_isnan(frexpf(NAN, &e.exponent)) ||
        !__builtin_isnan(modf(NAN, &d.integral)) || !__builtin_isnan(d.integral) ||
        !__builtin_isnan(modff(NAN, &f.integral)) || !__builtin_isnan(f.integral)) return 7;
    return 0;
}

// Native errno is deliberately disturbed through a test-only host callback.
// The Android cell must remain independent, stable and private to each thread.
#include <errno.h>
extern int cordial_probe_native_errno(int);
extern int cordial_probe_errno_sync(int, void*);
int cordial_errno_worker(int id) {
    int saved = cordial_probe_native_errno(1000 + id);
    int* cell = __errno();
    if (!cell || *cell != 0 || cordial_probe_native_errno(-1) != 1000 + id) return 10;
    errno = 2000 + id;
    if (cordial_probe_errno_sync(id, cell)) return 11;
    // The barrier's sleep is a host operation; establish its errno baseline anew.
    cordial_probe_native_errno(1000 + id);
    if (__errno() != cell || errno != 2000 + id) return 12;
    if (!__builtin_isnan(log(-1.0)) || errno != EDOM) return 13;
    if (log(1.0) != 0 || errno != EDOM) return 14;
    double pole = log(-0.0);
    if (!__builtin_isinf(pole) || !__builtin_signbit(pole) || errno != ERANGE) return 15;
    errno = 2000 + id;
    if (!__builtin_isnan(log(NAN)) || errno != 2000 + id ||
        !__builtin_isinf(log(INFINITY)) || errno != 2000 + id) return 16;
    if (!__builtin_isnan(logf(-1.0f)) || errno != EDOM) return 17;
    if (logf(1.0f) != 0 || errno != EDOM) return 18;
    float fpole = logf(0.0f);
    if (!__builtin_isinf(fpole) || !__builtin_signbit(fpole) || errno != ERANGE) return 19;
    errno = 2000 + id;
    if (!__builtin_isnan(logf(NAN)) || errno != 2000 + id ||
        !__builtin_isinf(logf(INFINITY)) || errno != 2000 + id) return 20;
    if (cordial_probe_native_errno(-1) != 1000 + id || __errno() != cell) return 21;
    cordial_probe_native_errno(saved);
    return 0;
}
