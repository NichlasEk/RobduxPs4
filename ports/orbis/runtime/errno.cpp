#include "pthread_abi.h"
#include <cerrno>
#include <cstdlib>
#include <cstdint>

namespace {
int32_t once;
int key;
void initialise() {
    if (cordial_guest_key_create(&key, &std::free)) std::abort();
}
}

extern "C" int* cordial_guest_errno() {
    // The loader and SDK use native errno; guest writes must not corrupt it.
    const int saved = errno;
    if (cordial_guest_once(&once, &initialise)) std::abort();
    auto* value = static_cast<int*>(cordial_guest_getspecific(key));
    if (!value) {
        value = static_cast<int*>(std::calloc(1, sizeof(int)));
        // __errno cannot return an error or a shared fallback cell safely.
        if (!value || cordial_guest_setspecific(key, value)) std::abort();
    }
    errno = saved;
    return value;
}
