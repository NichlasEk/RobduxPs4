#include "native_signals.h"
#include "jump.h"
#include <signal.h>
#include <pthread.h>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cerrno>
extern "C" unsigned* cordial_signal_depth();
// Private bridge format: eight register words, mask flag, 16 mask bytes.
// Android's public jmp_buf has 88 bytes; sigjmp_buf has 96. Neither is native.
struct Jump { uint64_t registers[8],mask_saved; unsigned char mask[16]; };
static_assert(sizeof(Jump)==88,"Android x86-64 jmp_buf capacity");
extern "C" void cordial_jump_save_mask(Jump* buffer,int save) {
    const int error=errno;
    auto* depth=cordial_signal_depth();
    buffer->mask_saved=(save!=0)|(uint64_t(depth?*depth:0)<<1);std::memset(buffer->mask,0,sizeof(buffer->mask));
    if(save) {
        sigset_t current{};
        if(pthread_sigmask(cordial::native_signal::replace,nullptr,&current))std::abort();
        const auto* bytes=reinterpret_cast<const unsigned char*>(&current);
        // Refuse an unrepresentable native mask instead of silently truncating.
        for(size_t i=sizeof(buffer->mask);i<sizeof(current);++i)if(bytes[i])std::abort();
        std::memcpy(buffer->mask,&current,sizeof(current)<sizeof(buffer->mask)?sizeof(current):sizeof(buffer->mask));
    }
    errno=error;
}
extern "C" void cordial_jump_restore_mask(const Jump* buffer) {
    const int error=errno;
    if(auto* depth=cordial_signal_depth())*depth=static_cast<unsigned>(buffer->mask_saved>>1);
    if(buffer->mask_saved&1) {
        sigset_t saved{};
        std::memcpy(&saved,buffer->mask,sizeof(saved)<sizeof(buffer->mask)?sizeof(saved):sizeof(buffer->mask));
        if(pthread_sigmask(cordial::native_signal::replace,&saved,nullptr))std::abort();
    }
    errno=error;
}
extern "C" int cordial_guest_setjmp(void*) __attribute__((returns_twice));
extern "C" int cordial_guest__setjmp(void*) __attribute__((returns_twice));
extern "C" int cordial_guest_sigsetjmp(void*,int) __attribute__((returns_twice));
extern "C" void cordial_guest_longjmp(void*,int) __attribute__((noreturn));
namespace cordial {
Symbols jump_symbols() {
    return {{"setjmp",reinterpret_cast<void*>(&cordial_guest_setjmp)},
            {"_setjmp",reinterpret_cast<void*>(&cordial_guest__setjmp)},
            {"sigsetjmp",reinterpret_cast<void*>(&cordial_guest_sigsetjmp)},
            {"longjmp",reinterpret_cast<void*>(&cordial_guest_longjmp)},
            {"_longjmp",reinterpret_cast<void*>(&cordial_guest_longjmp)},
            {"siglongjmp",reinterpret_cast<void*>(&cordial_guest_longjmp)}};
}
}
