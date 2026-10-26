#include "pthread_abi.h"
#include <cerrno>
#include <cstdlib>
#include <cstdint>

namespace {
struct State {int error;int host_error;char error_text[64];};
int32_t once;
int key;
void initialise() {
    if (cordial_guest_key_create(&key, &std::free)) std::abort();
}

State* thread_state() {
    // The loader and SDK use native errno; guest writes must not corrupt it.
    const int saved = errno;
    if (cordial_guest_once(&once, &initialise)) std::abort();
    auto* value = static_cast<State*>(cordial_guest_getspecific(key));
    if (!value) {
        value = static_cast<State*>(std::calloc(1, sizeof(State)));
        // __errno cannot return an error or a shared fallback cell safely.
        if (!value || cordial_guest_setspecific(key, value)) std::abort();
    }
    errno = saved;
    return value;
}

}
extern "C" int* cordial_guest_errno(){return &thread_state()->error;}
extern "C" char* cordial_guest_error_buffer(){return thread_state()->error_text;}

extern "C" int* cordial_guest_h_errno(){return &thread_state()->host_error;}
