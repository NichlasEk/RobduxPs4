#include "surface_trace.h"
#include "tls_trace.h"
// Bionic x86-64 guest objects are keys, never native pthread objects. Even
// matching sizes hide different initialisers, mutex type numbers and errnos.
#include <atomic>
#include "error.h"
using cordial::guest_error;
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
#include <ctime>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
// SDK declares this as void(); the kernel ABI takes an attribute handle and clock ID.
extern "C" int native_cond_setclock(OrbisPthreadCondattr*, int) __asm__("scePthreadCondattrSetclock");
#endif

namespace {
struct Entry { void* guest; pthread_mutex_t host; Entry* next; };
Entry* entries;
std::atomic_flag registry = ATOMIC_FLAG_INIT;
struct Guard {
    std::atomic_flag& lock;
    explicit Guard(std::atomic_flag& flag = registry) : lock(flag) {
        while (lock.test_and_set(std::memory_order_acquire)) {}
    }
    ~Guard() { lock.clear(std::memory_order_release); }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
};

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

namespace {
struct Condition { void* guest; pthread_cond_t host; Condition* next; unsigned waiters; Entry* bound; };
Condition* conditions;
Condition* get_condition(void* guest, int* error, bool initialise = false, int64_t flags = 0) {
    if (!guest) { *error = 22; return nullptr; }
    for (Condition* c = conditions; c; c = c->next) {
        if (c->guest == guest) {
            if (initialise) { *error = 16; return nullptr; }
            return c;
        }
    }
    if (!initialise) {
        uint32_t state;
        std::memcpy(&state, guest, sizeof(state));
        flags = state;
    }
    if (flags & 1) { *error = 95; return nullptr; }
    if (flags & ~2LL) { *error = 22; return nullptr; }
    auto* c = static_cast<Condition*>(std::calloc(1, sizeof(Condition)));
    if (!c) { *error = 12; return nullptr; }
    const bool monotonic = (flags & 2) != 0;
#ifdef CORDIAL_ORBIS
    union { OrbisPthreadCondattr attr; void* handle; } storage{};
    *error = guest_error(scePthreadCondattrInit(&storage.attr));
    if (!*error) {
        // Android/Linux monotonic is 1; the Orbis kernel ID is 4.
        *error = guest_error(native_cond_setclock(&storage.attr, monotonic ? 4 : 0));
        if (!*error) *error = guest_error(scePthreadCondInit(&c->host, &storage.attr, "cordial-guest-cond"));
        int released = guest_error(scePthreadCondattrDestroy(&storage.attr));
        if (!*error && released) {
            scePthreadCondDestroy(&c->host);
            *error = released;
        }
    }
#else
    pthread_condattr_t attr;
    *error = guest_error(pthread_condattr_init(&attr));
    if (!*error) {
        *error = guest_error(pthread_condattr_setclock(&attr, monotonic ? CLOCK_MONOTONIC : CLOCK_REALTIME));
        if (!*error) *error = guest_error(pthread_cond_init(&c->host, &attr));
        int released = guest_error(pthread_condattr_destroy(&attr));
        if (!*error && released) {
            pthread_cond_destroy(&c->host);
            *error = released;
        }
    }
#endif
    if (*error) { std::free(c); return nullptr; }
    c->guest = guest;
    c->next = conditions;
    conditions = c;
    return c;
}
}
extern "C" {
int cordial_guest_condattr_init(void* attr) { return cordial_guest_mutexattr_init(attr); }
int cordial_guest_condattr_destroy(void* attr) { return attr ? 0 : 22; }
int cordial_guest_condattr_setclock(void* attr, int clock) {
    if (!attr || (clock != 0 && clock != 1)) return 22;
    int64_t flags;
    std::memcpy(&flags, attr, sizeof(flags));
    flags = (flags & ~2LL) | (static_cast<int64_t>(clock) << 1);
    std::memcpy(attr, &flags, sizeof(flags));
    return 0;
}
int cordial_guest_cond_init(void* guest, const void* attr) {
    int64_t flags = 0;
    if (attr) std::memcpy(&flags, attr, sizeof(flags));
    Guard guard;
    int error = 0;
    get_condition(guest, &error, true, flags);
    return error;
}
int cordial_guest_cond_destroy(void* guest) {
    Guard guard;
    int error = 0;
    Condition* c = get_condition(guest, &error);
    if (!c) return error;
    if (c->waiters) return 16;
#ifdef CORDIAL_ORBIS
    error = guest_error(scePthreadCondDestroy(&c->host));
#else
    error = guest_error(pthread_cond_destroy(&c->host));
#endif
    if (error) return error;
    Condition** link = &conditions;
    while (*link != c) link = &(*link)->next;
    *link = c->next;
    std::free(c);
    const uint32_t invalid = 0xffffffffu;
    std::memcpy(guest, &invalid, sizeof(invalid));
    return 0;
}
static int wait_condition(void* guest, void* mutex, const timespec* deadline) {
    int error = 0;
    Condition* c;
    Entry* m;
    {
        Guard guard;
        c = get_condition(guest, &error);
        if (!c) return error;
        m = get(mutex, &error);
        if (!m) return error;
        if (c->waiters && c->bound != m) return 22;
        c->bound = m;
        ++c->waiters;
    }
    cordial::surface_trace(deadline?"timed-wait":"wait",long(guest),long(mutex),0,__builtin_return_address(0));
    // Never hold the registry across a blocking wait; the kernel atomically
    // releases/reacquires the actual mutex used by the mutex adapter.
#ifdef CORDIAL_ORBIS
    // The POSIX entry point uses an absolute deadline and returns raw Orbis
    // errno, unlike scePthreadCondTimedwait's relative duration/kernel errors.
    error = deadline ? guest_error(pthread_cond_timedwait(&c->host, &m->host, deadline), false)
                     : guest_error(scePthreadCondWait(&c->host, &m->host));
#else
    error = guest_error(deadline ? pthread_cond_timedwait(&c->host, &m->host, deadline)
                                : pthread_cond_wait(&c->host, &m->host));
#endif
    cordial::surface_trace("wait-return",long(guest),long(mutex),error,__builtin_return_address(0));
    { Guard guard; if (!--c->waiters) c->bound = nullptr; }
    return error;
}
int cordial_guest_cond_wait(void* guest, void* mutex) { return wait_condition(guest, mutex, nullptr); }
int cordial_guest_cond_timedwait(void* guest, void* mutex, const void* timeout) {
    if (!timeout) return 22;
    struct GuestTime { int64_t sec, nsec; } value;
    std::memcpy(&value, timeout, sizeof(value));
    if (value.nsec < 0 || value.nsec >= 1000000000) return 22;
    if (value.sec < 0) return 110;
    timespec deadline{value.sec, value.nsec};
    return wait_condition(guest, mutex, &deadline);
}
static int notify_condition(void* guest, bool all) {
    cordial::surface_trace(all?"broadcast":"signal",long(guest),0,0,__builtin_return_address(0));
    Guard guard;
    int error = 0;
    Condition* c = get_condition(guest, &error);
    if (!c) return error;
#ifdef CORDIAL_ORBIS
    return guest_error(all ? scePthreadCondBroadcast(&c->host) : scePthreadCondSignal(&c->host));
#else
    return guest_error(all ? pthread_cond_broadcast(&c->host) : pthread_cond_signal(&c->host));
#endif
}
int cordial_guest_cond_signal(void* guest) { return notify_condition(guest, false); }
int cordial_guest_cond_broadcast(void* guest) { return notify_condition(guest, true); }
}

namespace {
struct Key { int32_t guest; pthread_key_t host; Key* next; };
// Partition searches without limiting the number of live guest keys.
// Keep native accesses under this lock: deletion may recycle a native key.
constexpr unsigned key_bucket_count = 256;
Key* keys[key_bucket_count];
std::atomic_flag key_registry = ATOMIC_FLAG_INIT;
Key*& key_bucket(int32_t guest) {
    return keys[static_cast<uint32_t>(guest) % key_bucket_count];
}
int64_t next_key = 1;
Key** find_key(int32_t guest) {
    Key** link = &key_bucket(guest);
    while (*link && (*link)->guest != guest) link = &(*link)->next;
    return link;
}
}
extern "C" {
int cordial_guest_key_create(void* destination, void (*destructor)(void*)) {
    if (!destination) return 22;
    Guard guard(key_registry);
    if (next_key > INT32_MAX) return 11;
    auto* key = static_cast<Key*>(std::calloc(1, sizeof(Key)));
    if (!key) return 12;
#ifdef CORDIAL_ORBIS
    int result = guest_error(scePthreadKeyCreate(&key->host, destructor));
#else
    int result = guest_error(pthread_key_create(&key->host, destructor));
#endif
    if (result) { cordial::tls_event("create",0,result,false,-1,__builtin_return_address(0));std::free(key); return result; }
    key->guest = static_cast<int32_t>(next_key++);
    key->next = key_bucket(key->guest);
    key_bucket(key->guest) = key;
    cordial::tls_event("create",key->guest,0,false,-1,__builtin_return_address(0));
    std::memcpy(destination, &key->guest, sizeof(key->guest));
    return 0;
}
int cordial_guest_key_delete(int32_t guest) {
    Guard guard(key_registry);
    Key** link = find_key(guest);
    if (!*link) return 22;
    Key* key = *link;
#ifdef CORDIAL_ORBIS
    int result = guest_error(scePthreadKeyDelete(key->host));
#else
    int result = guest_error(pthread_key_delete(key->host));
#endif
    if (result) return result;
    cordial::tls_event("delete",guest,0,false,-1,__builtin_return_address(0));
    *link = key->next;
    std::free(key);
    return 0;
}
int cordial_guest_setspecific(int32_t guest, const void* value) {
    Guard guard(key_registry);
    Key* key = *find_key(guest);
    if (!key){cordial::tls_event("set",guest,22,value!=nullptr,-1,__builtin_return_address(0));return 22;}
#ifdef CORDIAL_ORBIS
    int result=guest_error(scePthreadSetspecific(key->host, value));
#else
    int result=guest_error(pthread_setspecific(key->host, value));
#endif
    if(cordial::tls_trace_enabled.load(std::memory_order_relaxed)){
        const int saved=errno;int* cell=cordial_guest_errno();const int guest_error=*cell;
#ifdef CORDIAL_ORBIS
        void* readback=scePthreadGetspecific(key->host);
#else
        void* readback=pthread_getspecific(key->host);
#endif
        cordial::tls_event("set",guest,result,value!=nullptr,result?-1:int(readback==value),__builtin_return_address(0));
        *cell=guest_error;errno=saved;
    }
    return result;
}
void* cordial_guest_getspecific(int32_t guest) {
    Guard guard(key_registry);
    Key* key = *find_key(guest);
    if (!key){cordial::tls_get_event(guest,nullptr,false,__builtin_return_address(0));return nullptr;}
#ifdef CORDIAL_ORBIS
    void* value=scePthreadGetspecific(key->host);
#else
    void* value=pthread_getspecific(key->host);
#endif
    cordial::tls_get_event(guest,value,true,__builtin_return_address(0));
    return value;
}
int cordial_guest_once(void* control, void (*initialise)()) {
    if (!control || !initialise || (reinterpret_cast<uintptr_t>(control) & 3)) return 22;
    // The x86-64 Bionic control is a four-byte word (0=new, 1=busy, 2=done).
    // Publish completion only after the guest callback's writes are visible.
    auto* state = static_cast<int32_t*>(control);
    for (;;) {
        int32_t current = __atomic_load_n(state, __ATOMIC_ACQUIRE);
        if (current == 2) return 0;
        if (current == 0) {
            if (__atomic_compare_exchange_n(state, &current, 1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
                initialise();
                __atomic_store_n(state, 2, __ATOMIC_RELEASE);
                return 0;
            }
        } else if (current != 1) {
            return 22;
        }
        // There is no Linux futex on Orbis. Yield while another caller owns
        // initialisation rather than making an unsupported syscall.
#ifdef CORDIAL_ORBIS
        sceKernelUsleep(50);
#else
        timespec pause{0, 50000};
        nanosleep(&pause, nullptr);
#endif
    }
}
}
