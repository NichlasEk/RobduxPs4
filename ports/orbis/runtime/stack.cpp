#include "providers.h"
#include "pthread_abi.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
// Typed ABI from the pinned platform implementation; SDK declares void().
extern "C" int native_random(void*,size_t) __asm__("sceRandomGetRandomNumber");
#endif
namespace {
alignas(8) uintptr_t guard;
int32_t once;
[[noreturn]] void failure() {
    std::fputs("Cordial: stack protector failure\n",stderr);
    std::abort();
}
void initialize() {
    for(int attempt=0;attempt<4;++attempt) {
#ifdef CORDIAL_ORBIS
        if(native_random(&guard,sizeof(guard))!=0)std::abort();
#else
        if(getentropy(&guard,sizeof(guard)))std::abort();
#endif
        if(guard)return;
    }
    std::abort(); // Never publish a missing/predictable fallback guard.
}
}
namespace cordial {
Symbols stack_symbols() {
    static_assert(sizeof(guard)==8,"Android stack guard ABI");
    const int saved=errno;
    if(cordial_guest_once(&once,&initialize))std::abort();
    errno=saved;
    return {{"__stack_chk_guard",&guard},
            {"__stack_chk_fail",reinterpret_cast<void*>(&failure)}};
}
}
