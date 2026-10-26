#include "pthread_abi.h"
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif

namespace {
struct State {int error;int host_error;char error_text[64];unsigned signal_depth;void* locale;};
int32_t once;
pthread_key_t key;
void initialise() {
#ifdef CORDIAL_ORBIS
    if (scePthreadKeyCreate(&key, &std::free)) std::abort();
#else
    if (pthread_key_create(&key, &std::free)) std::abort();
#endif
}

State* prepared_state() {
    if (__atomic_load_n(&once, __ATOMIC_ACQUIRE) != 2) return nullptr;
#ifdef CORDIAL_ORBIS
    return static_cast<State*>(scePthreadGetspecific(key));
#else
    return static_cast<State*>(pthread_getspecific(key));
#endif
}
State* thread_state() {
    // The loader and SDK use native errno; guest writes must not corrupt it.
    const int saved = errno;
    if (cordial_guest_once(&once, &initialise)) std::abort();
    auto* value = prepared_state();
    if (!value) {
        value = static_cast<State*>(std::calloc(1, sizeof(State)));
        // __errno cannot return an error or a shared fallback cell safely.
        if (!value) std::abort();
#ifdef CORDIAL_ORBIS
        if (scePthreadSetspecific(key, value)) std::abort();
#else
        if (pthread_setspecific(key, value)) std::abort();
#endif
    }
    errno = saved;
    return value;
}

}
extern "C" int* cordial_guest_errno(){return &thread_state()->error;}
extern "C" char* cordial_guest_error_buffer(){return thread_state()->error_text;}

extern "C" int* cordial_guest_h_errno(){return &thread_state()->host_error;}

// Callbacks use this non-allocating lookup after guest-thread preparation.
extern "C" unsigned* cordial_signal_depth(){auto* s=prepared_state();return s?&s->signal_depth:nullptr;}

extern "C" void** cordial_guest_locale_slot(){return &thread_state()->locale;}
