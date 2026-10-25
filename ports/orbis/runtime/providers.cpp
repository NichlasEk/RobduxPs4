#include "providers.h"
#include "pthread_abi.h"
#include "math_abi.h"
#include "fortify.h"
#include <math.h>
#include <cfloat>
#include <cstring>
#include <cstdlib>
extern "C" int* cordial_guest_errno();

namespace { alignas(4) const unsigned char ipv6_any[16]={0}; }
namespace cordial {
Symbols pthread_symbols() {
    return {
#define PTHREAD_SYMBOL(name) {"pthread_" #name, reinterpret_cast<void*>(&cordial_guest_##name)},
#include "pthread_symbols.inc"
#undef PTHREAD_SYMBOL
    };
}
Symbols libc_symbols() {
    using MemoryResult = decltype(::memchr(static_cast<const void*>(nullptr), 0, 0));
    using CharResult = decltype(::strchr("", 0));
    auto symbols = pthread_symbols();
    symbols.emplace("in6addr_any",const_cast<unsigned char*>(ipv6_any));
    symbols.emplace("ldexp", reinterpret_cast<void*>(&cordial_guest_ldexp));
    symbols.emplace("__errno", reinterpret_cast<void*>(&cordial_guest_errno));
#define LIBC_SYMBOL(name, type) symbols.emplace(#name, reinterpret_cast<void*>(static_cast<type>(&::name)));
#include "memory_symbols.inc"
#undef LIBC_SYMBOL
#define FORTIFY_SYMBOL(name) symbols.emplace("__" #name, reinterpret_cast<void*>(&cordial_guest_##name));
#include "fortify_symbols.inc"
#undef FORTIFY_SYMBOL
    return symbols;
}
Symbols math_symbols() {
    static_assert(sizeof(float) == 4 && FLT_MANT_DIG == 24, "Android binary32");
    static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53, "Android binary64");
    // Wrappers isolate native errno and FP controls; direct exports are bounded.
    // Other functions need individual errno/fenv handling; Android x86-64 long
    // double is binary128 and must never be forwarded to Orbis extended80.
    return {
        {"ldexpf", reinterpret_cast<void*>(&cordial_guest_ldexpf)},
#define MATH_TRIG_UNARY(name,type) {#name,reinterpret_cast<void*>(&cordial_guest_##name)},
#define MATH_TRIG_BINARY(name,type) MATH_TRIG_UNARY(name,type)
#define MATH_TRIG_PAIR(name,type) MATH_TRIG_UNARY(name,type)
#include "math_trig.inc"
#undef MATH_TRIG_UNARY
#undef MATH_TRIG_BINARY
#undef MATH_TRIG_PAIR
#define MATH_WRAPPER(name, type) {#name, reinterpret_cast<void*>(&cordial_guest_##name)},
#include "math_wrappers.inc"
#undef MATH_WRAPPER
#define MATH_BINARY(name, type) {#name, reinterpret_cast<void*>(&cordial_guest_##name)},
#define MATH_QUOTIENT(name, type) MATH_BINARY(name, type)
#include "math_remainders.inc"
#undef MATH_BINARY
#undef MATH_QUOTIENT
#define MATH_SYMBOL(name, type) {#name, reinterpret_cast<void*>(static_cast<type>(&::name))},
#include "math_symbols.inc"
#undef MATH_SYMBOL
    };
}
}
