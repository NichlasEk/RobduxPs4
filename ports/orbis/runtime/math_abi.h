#pragma once
extern "C" {
double cordial_guest_ldexp(double, int);
float cordial_guest_ldexpf(float, int);
#define MATH_WRAPPER(name, type, domain) type cordial_guest_##name(type);
#include "math_wrappers.inc"
#undef MATH_WRAPPER
#define MATH_BINARY(name, type) type cordial_guest_##name(type, type);
#define MATH_QUOTIENT(name, type) type cordial_guest_##name(type, type, int*);
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT
#define MATH_TRIG_UNARY(name,type) type cordial_guest_##name(type);
#define MATH_TRIG_BINARY(name,type) type cordial_guest_##name(type,type);
#define MATH_TRIG_PAIR(name,type) void cordial_guest_##name(type,type*,type*);
#include "math_trig.inc"
#undef MATH_TRIG_UNARY
#undef MATH_TRIG_BINARY
#undef MATH_TRIG_PAIR
}
