// Bionic x86-64 guest objects are keys, never native pthread objects. Even
// matching sizes hide different initialisers, mutex type numbers and errnos.
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif

namespace {
struct Entry { void* guest; pthread_mutex_t host; Entry* next; };
Entry* entries;
std::atomic_flag registry = ATOMIC_FLAG_INIT;
struct Guard {
    Guard() { while (registry.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { registry.clear(std::memory_order_release); }
};
int guest_error(int value) {
    if (!value) return 0;
#ifdef CORDIAL_ORBIS
    const unsigned code = static_cast<unsigned>(value);
    if ((code & 0xffff0000u) != 0x80020000u) return 5; // Unknown kernel error: EIO.
    value = code & 0xffffu;
#endif
    switch (value) {
        case EPERM: return 1;
        case ENOMEM: return 12;
        case EBUSY: return 16;
        case EINVAL: return 22;
        case EDEADLK: return 35;
        case EAGAIN: return 11;
        default: return 5;
    }
}
int make(Entry* entry, int type) {
    const int native = type == 1 ? PTHREAD_MUTEX_RECURSIVE :
                       type == 2 ? PTHREAD_MUTEX_ERRORCHECK : PTHREAD_MUTEX_NORMAL;
#ifdef CORDIAL_ORBIS
    union { OrbisPthreadMutexattr attr; void* handle; } storage{};
    int result = scePthreadMutexattrInit(&storage.attr);
    if (result) return guest_error(result);
    result = scePthreadMutexattrSettype(&storage.attr, native);
    if (!result) result = scePthreadMutexInit(&entry->host, &storage.attr, "cordial-guest");
    int destroyed = scePthreadMutexattrDestroy(&storage.attr);
    if (!result && destroyed) {
        scePthreadMutexDestroy(&entry->host);
        result = destroyed;
    }
#else
    pthread_mutexattr_t attr;
    int result = pthread_mutexattr_init(&attr);
    if (result) return guest_error(result);
    result = pthread_mutexattr_settype(&attr, native);
    if (!result) result = pthread_mutex_init(&entry->host, &attr);
    int destroyed = pthread_mutexattr_destroy(&attr);
    if (!result && destroyed) {
        pthread_mutex_destroy(&entry->host);
        result = destroyed;
    }
#endif
    return guest_error(result);
}
// Caller holds registry. POSIX requires callers to exclude destruction while
// another thread is using a mutex, so operations can release the registry lock.
Entry* get(void* guest, int* error, bool explicit_init = false, int type = 0) {
    if (!guest) { *error = 22; return nullptr; }
    for (Entry* e = entries; e; e = e->next) {
        if (e->guest == guest) {
            if (explicit_init) { *error = 16; return nullptr; }
            return e;
        }
    }
    if (!explicit_init) {
        uint32_t state;
        std::memcpy(&state, guest, sizeof(state));
        if (state & 0x2000) { *error = 95; return nullptr; } // Process-shared unsupported.
        if (state & ~0xc000u) { *error = 22; return nullptr; }
        type = (state >> 14) & 3;
        if (type == 3) { *error = 22; return nullptr; }
    }
    auto* entry = static_cast<Entry*>(std::calloc(1, sizeof(Entry)));
    if (!entry) { *error = 12; return nullptr; }
    *error = make(entry, type);
    if (*error) { std::free(entry); return nullptr; }
    entry->guest = guest;
    entry->next = entries;
    entries = entry;
    return entry;
}
}
extern "C" {
int cordial_guest_mutexattr_init(void* attr) {
    if (!attr) return 22;
    const int64_t zero = 0;
    std::memcpy(attr, &zero, sizeof(zero));
    return 0;
}
int cordial_guest_mutexattr_settype(void* attr, int type) {
    if (!attr || type < 0 || type > 2) return 22;
    const int64_t value = type;
    std::memcpy(attr, &value, sizeof(value));
    return 0;
}
int cordial_guest_mutexattr_destroy(void* attr) { return attr ? 0 : 22; }
int cordial_guest_mutex_init(void* guest, const void* attr) {
    int64_t type = 0;
    if (attr) std::memcpy(&type, attr, sizeof(type));
    if (type < 0 || type > 2) return 95;
    Guard guard;
    int error = 0;
    get(guest, &error, true, static_cast<int>(type));
    return error;
}
int cordial_guest_mutex_destroy(void* guest) {
    Guard guard;
    int error = 0;
    Entry* entry = get(guest, &error);
    if (!entry) return error;
#ifdef CORDIAL_ORBIS
    error = guest_error(scePthreadMutexDestroy(&entry->host));
#else
    error = guest_error(pthread_mutex_destroy(&entry->host));
#endif
    if (error) return error;
    Entry** link = &entries;
    while (*link != entry) link = &(*link)->next;
    *link = entry->next;
    std::free(entry);
    const uint32_t invalid = 0xffffffffu;
    std::memcpy(guest, &invalid, sizeof(invalid));
    return 0;
}
static int cordial_guest_mutex_operation(void* guest, int operation) {
    int error = 0;
    Entry* entry;
    { Guard guard; entry = get(guest, &error); }
    if (!entry) return error;
#ifdef CORDIAL_ORBIS
    int result = operation == 0 ? scePthreadMutexLock(&entry->host) :
                 operation == 1 ? scePthreadMutexTrylock(&entry->host) : scePthreadMutexUnlock(&entry->host);
#else
    int result = operation == 0 ? pthread_mutex_lock(&entry->host) :
                 operation == 1 ? pthread_mutex_trylock(&entry->host) : pthread_mutex_unlock(&entry->host);
#endif
    return guest_error(result);
}
int cordial_guest_mutex_lock(void* g) { return cordial_guest_mutex_operation(g, 0); }
int cordial_guest_mutex_trylock(void* g) { return cordial_guest_mutex_operation(g, 1); }
int cordial_guest_mutex_unlock(void* g) { return cordial_guest_mutex_operation(g, 2); }
}
