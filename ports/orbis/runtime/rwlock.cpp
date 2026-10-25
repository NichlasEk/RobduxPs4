#include "error.h"
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
using cordial::guest_error;
namespace {
struct Entry { void* guest; pthread_rwlock_t host; unsigned calls, holds; Entry* next; };
Entry* entries;
std::atomic_flag registry = ATOMIC_FLAG_INIT;
struct Guard {
    Guard() { while (registry.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { registry.clear(std::memory_order_release); }
};
Entry* resolve(void* guest, int* error, bool initialise = false) {
    if (!guest) { *error = 22; return nullptr; }
    for (Entry* e = entries; e; e = e->next) if (e->guest == guest) {
        if (initialise) { *error = 16; return nullptr; }
        return e;
    }
    if (!initialise) {
        // Only the all-zero Bionic x86-64 static initializer is supported.
        const unsigned char zero[56]{};
        if (std::memcmp(guest, zero, sizeof(zero))) { *error = 22; return nullptr; }
    }
    auto* e = static_cast<Entry*>(std::calloc(1, sizeof(Entry)));
    if (!e) { *error = 12; return nullptr; }
#ifdef CORDIAL_ORBIS
    *error = guest_error(scePthreadRwlockInit(&e->host, nullptr, "cordial-guest-rwlock"));
#else
    *error = guest_error(pthread_rwlock_init(&e->host, nullptr));
#endif
    if (*error) { std::free(e); return nullptr; }
    e->guest = guest;
    e->next = entries;
    entries = e;
    return e;
}
int operate(void* guest, int operation) {
    Entry* e;
    int error = 0;
    {
        Guard guard;
        e = resolve(guest, &error);
        if (!e) return error;
        if (operation == 4 && !e->holds) return 22;
        ++e->calls;
    }
    // Blocking acquisition must not retain the registry lock. calls/holds
    // prevent destroying native storage while a caller waits or owns a lock.
#ifdef CORDIAL_ORBIS
    switch (operation) {
        case 0: error = guest_error(scePthreadRwlockRdlock(&e->host)); break;
        case 1: error = guest_error(scePthreadRwlockWrlock(&e->host)); break;
        case 2: error = guest_error(scePthreadRwlockTryrdlock(&e->host)); break;
        case 3: error = guest_error(scePthreadRwlockTrywrlock(&e->host)); break;
        default: error = guest_error(scePthreadRwlockUnlock(&e->host)); break;
    }
#else
    switch (operation) {
        case 0: error = guest_error(pthread_rwlock_rdlock(&e->host)); break;
        case 1: error = guest_error(pthread_rwlock_wrlock(&e->host)); break;
        case 2: error = guest_error(pthread_rwlock_tryrdlock(&e->host)); break;
        case 3: error = guest_error(pthread_rwlock_trywrlock(&e->host)); break;
        default: error = guest_error(pthread_rwlock_unlock(&e->host)); break;
    }
#endif
    {
        Guard guard;
        --e->calls;
        if (!error) { if (operation == 4) --e->holds; else ++e->holds; }
    }
    return error;
}
}
extern "C" {
int cordial_guest_rwlockattr_init(void* guest) {
    if (!guest) return 22;
    const int64_t value = 0;
    std::memcpy(guest, &value, sizeof(value));
    return 0;
}
int cordial_guest_rwlockattr_destroy(void* guest) { return guest ? 0 : 22; }
int cordial_guest_rwlock_init(void* guest, const void* attr) {
    int64_t value = 0;
    if (attr) std::memcpy(&value, attr, sizeof(value));
    if (value != 0) return 95; // Shared/non-default-preference attributes are unsupported.
    Guard guard;
    int error = 0;
    resolve(guest, &error, true);
    return error;
}
int cordial_guest_rwlock_destroy(void* guest) {
    Guard guard;
    int error = 0;
    Entry* e = resolve(guest, &error);
    if (!e) return error;
    if (e->calls || e->holds) return 16;
#ifdef CORDIAL_ORBIS
    error = guest_error(scePthreadRwlockDestroy(&e->host));
#else
    error = guest_error(pthread_rwlock_destroy(&e->host));
#endif
    if (error) return error;
    Entry** link = &entries;
    while (*link != e) link = &(*link)->next;
    *link = e->next;
    std::free(e);
    const uint32_t invalid = 0xffffffffu;
    std::memcpy(guest, &invalid, sizeof(invalid));
    return 0;
}
int cordial_guest_rwlock_rdlock(void* g) { return operate(g, 0); }
int cordial_guest_rwlock_wrlock(void* g) { return operate(g, 1); }
int cordial_guest_rwlock_tryrdlock(void* g) { return operate(g, 2); }
int cordial_guest_rwlock_trywrlock(void* g) { return operate(g, 3); }
int cordial_guest_rwlock_unlock(void* g) { return operate(g, 4); }
}
