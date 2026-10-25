#include "providers.h"
#include "pthread_abi.h"
#include <math.h>
#include <cfloat>
extern "C" int* cordial_guest_errno();
extern "C" double cordial_guest_log(double);
extern "C" float cordial_guest_logf(float);

namespace cordial {
Symbols pthread_symbols() {
    return {
#define PTHREAD_SYMBOL(name) {"pthread_" #name, reinterpret_cast<void*>(&cordial_guest_##name)},
#include "pthread_symbols.inc"
#undef PTHREAD_SYMBOL
    };
}
Symbols libc_symbols() {
    auto symbols = pthread_symbols();
    symbols.emplace("__errno", reinterpret_cast<void*>(&cordial_guest_errno));
    return symbols;
}
Symbols math_symbols() {
    static_assert(sizeof(float) == 4 && FLT_MANT_DIG == 24, "Android binary32");
    static_assert(sizeof(double) == 8 && DBL_MANT_DIG == 53, "Android binary64");
    // These operations do not report domain/range errors through errno.
    // Other functions need individual errno/fenv handling; Android x86-64 long
    // double is binary128 and must never be forwarded to Orbis extended80.
    return {
        {"log", reinterpret_cast<void*>(&cordial_guest_log)},
        {"logf", reinterpret_cast<void*>(&cordial_guest_logf)},
#define MATH_SYMBOL(name, type) {#name, reinterpret_cast<void*>(static_cast<type>(&::name))},
#include "math_symbols.inc"
#undef MATH_SYMBOL
    };
}
}
