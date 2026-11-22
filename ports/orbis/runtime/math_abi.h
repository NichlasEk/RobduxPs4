#pragma once
extern "C" {
__float128 cordial_guest_roundl(__float128);
long long cordial_guest_llroundl(__float128);
__float128 cordial_guest_powl(__float128,__float128);
__float128 cordial_guest_fmal(__float128,__float128,__float128);
long cordial_guest_lround(double);
long cordial_guest_lroundf(float);
long long cordial_guest_llround(double);
long long cordial_guest_llroundf(float);
int cordial_guest_finitef(float);
int cordial_guest_ilogb(double);
double cordial_guest_nan(const char*);
double cordial_guest_ldexp(double, int);
float cordial_guest_ldexpf(float, int);
#define MATH_WRAPPER(name, type) type cordial_guest_##name(type);
#include "math_wrappers.inc"
#undef MATH_WRAPPER
#define MATH_BINARY(name, type) type cordial_guest_##name(type, type);
#define MATH_QUOTIENT(name, type) type cordial_guest_##name(type, type, int*);
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT
#define MATH_UNARY(name,type) type cordial_guest_##name(type);
#define MATH_TWOARG(name,type) type cordial_guest_##name(type,type);
#define MATH_PAIR(name,type) void cordial_guest_##name(type,type*,type*);
#include "math_trig.inc"
#include "math_power.inc"
#undef MATH_UNARY
#undef MATH_TWOARG
#undef MATH_PAIR
}
