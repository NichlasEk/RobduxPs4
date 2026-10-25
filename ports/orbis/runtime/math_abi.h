#pragma once
extern "C" {
#define MATH_WRAPPER(name, type, domain) type cordial_guest_##name(type);
#include "math_wrappers.inc"
#undef MATH_WRAPPER
}
