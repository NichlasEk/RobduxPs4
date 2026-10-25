#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#include <ctime>
#include <cstdint>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" {
int cordial_guest_rwlock_init(void*, const void*);
int cordial_guest_rwlock_destroy(void*);
int cordial_guest_rwlock_rdlock(void*);
int cordial_guest_rwlock_wrlock(void*);
int cordial_guest_rwlock_tryrdlock(void*);
int cordial_guest_rwlock_trywrlock(void*);
int cordial_guest_rwlock_unlock(void*);
int cordial_guest_rwlockattr_init(void*);
int cordial_guest_rwlockattr_destroy(void*);
int cordial_guest_setname_np(uint64_t, const char*);
int cordial_guest_getname_np(uint64_t, char*, size_t);
int cordial_guest_attr_init(void*);
int cordial_guest_attr_destroy(void*);
int cordial_guest_attr_setstacksize(void*, size_t);
int cordial_guest_attr_getstacksize(const void*, size_t*);
int cordial_guest_attr_getstack(const void*, void**, size_t*);
int cordial_guest_attr_setdetachstate(void*, int);
int cordial_guest_getattr_np(uint64_t, void*);
int cordial_guest_create(void*, const void*, void*(*)(void*), void*);
int cordial_guest_join(uint64_t, void**);
uint64_t cordial_guest_self();
int cordial_guest_equal(uint64_t, uint64_t);
void cordial_guest_exit(void*);
int cordial_guest_key_create(void*, void(*)(void*));
int cordial_guest_key_delete(int);
int cordial_guest_setspecific(int, const void*);
void* cordial_guest_getspecific(int);
int cordial_guest_once(void*, void(*)());
int cordial_guest_cond_timedwait(void*, void*, const void*);
int cordial_guest_cond_init(void*, const void*);
int cordial_guest_cond_destroy(void*);
int cordial_guest_cond_wait(void*, void*);
int cordial_guest_cond_signal(void*);
int cordial_guest_cond_broadcast(void*);
int cordial_guest_condattr_init(void*);
int cordial_guest_condattr_destroy(void*);
int cordial_guest_condattr_setclock(void*, int);
int cordial_guest_mutex_init(void*, const void*);
int cordial_guest_mutexattr_init(void*);
int cordial_guest_mutexattr_settype(void*, int);
int cordial_guest_mutexattr_destroy(void*);
int cordial_guest_mutex_destroy(void*);
int cordial_guest_mutex_lock(void*);
int cordial_guest_mutex_trylock(void*);
int cordial_guest_mutex_unlock(void*);
}
#ifdef CORDIAL_ORBIS
extern "C" int native_probe_clock(int, timespec*) __asm__("sceKernelClockGettime");
#endif
static int probe_clock(int clock, void* result) {
    if (!result || (clock != 0 && clock != 1)) return 22;
    static_assert(sizeof(timespec) == 16, "guest timespec ABI");
#ifdef CORDIAL_ORBIS
    return native_probe_clock(clock == 1 ? 4 : 0, static_cast<timespec*>(result));
#else
    return clock_gettime(clock == 1 ? CLOCK_MONOTONIC : CLOCK_REALTIME, static_cast<timespec*>(result));
#endif
}
static int probe_long_name(uint64_t id) {
#ifdef CORDIAL_ORBIS
    pthread_t native;
    static_assert(sizeof(native) == sizeof(id), "thread ID ABI");
    std::memcpy(&native, &id, sizeof(id));
    return scePthreadRename(native, "0123456789abcdefghijklmnopqrstuv") == 0 ? 0 : -1;
#else
    (void)id;
    return 1; // Linux cannot create a 32-byte native thread name.
#endif
}
static int (*increment)();
static std::atomic<int> ready{0};
static std::atomic<bool> start{false};
static void pause_thread() {
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(1000);
#else
    usleep(1000);
#endif
}
static void* worker(void*) {
    ready.fetch_add(1);
    while (!start.load()) pause_thread();
    return reinterpret_cast<void*>(static_cast<long>(increment()));
}
static int (*resolve(void* guest, const char* name))() {
    void* symbol = linker::dlsym(guest, name);
    int (*function)();
    std::memcpy(&function, &symbol, sizeof(function));
    return function;
}
int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-mutex-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    linker::init();
    linker::load_library("libcordial_mutex.so", {
#define BIND(name) {"pthread_" #name, reinterpret_cast<void*>(&cordial_guest_##name)}
        BIND(mutex_init), BIND(mutex_destroy), BIND(mutex_lock), BIND(mutex_trylock),
        BIND(mutex_unlock), BIND(mutexattr_init), BIND(mutexattr_settype), BIND(mutexattr_destroy),
        BIND(cond_init), BIND(cond_destroy), BIND(cond_wait), BIND(cond_signal), BIND(cond_broadcast),
        BIND(condattr_init), BIND(condattr_destroy), BIND(condattr_setclock), BIND(cond_timedwait),
        BIND(key_create), BIND(key_delete), BIND(setspecific), BIND(getspecific), BIND(once),
        BIND(attr_init), BIND(attr_destroy), BIND(attr_setstacksize), BIND(attr_getstacksize),
        BIND(attr_getstack), BIND(attr_setdetachstate), BIND(getattr_np), BIND(create), BIND(join),
        BIND(self), BIND(equal), BIND(exit), BIND(setname_np), BIND(getname_np),
        BIND(rwlock_init), BIND(rwlock_destroy), BIND(rwlock_rdlock), BIND(rwlock_wrlock),
        BIND(rwlock_tryrdlock), BIND(rwlock_trywrlock), BIND(rwlock_unlock),
        BIND(rwlockattr_init), BIND(rwlockattr_destroy),
        {"cordial_probe_clock", reinterpret_cast<void*>(&probe_clock)},
        {"cordial_probe_long_name", reinterpret_cast<void*>(&probe_long_name)}
#undef BIND
    });
    void* guest = linker::dlopen(argc > 1 ? argv[1] : "/app0/libcordial_mutex_guest.so", 2);
    if (!guest) { std::fprintf(out, "FAIL load: %s\n", linker::dlerror()); return 1; }
    auto basics = resolve(guest, "cordial_mutex_basics");
    increment = resolve(guest, "cordial_mutex_increment");
    auto finish = resolve(guest, "cordial_mutex_finish");
    int result = basics ? basics() : -1;
    if (result || !increment || !finish) { std::fprintf(out, "FAIL basics %d\n", result); return 1; }
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, nullptr, "cordial-mutex");
#else
        int error = pthread_create(&threads[count], nullptr, worker, nullptr);
#endif
        if (error) break;
    }
    for (int i = 0; i < 5000 && ready.load() != count; ++i) pause_thread();
    bool passed = count == 4 && ready.load() == count;
    start.store(true);
    for (int i = 0; i < count; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        passed = passed && !error && !value;
    }
    if (!passed || finish()) { std::fprintf(out, "FAIL contention or cleanup\n"); return 1; }
    std::fprintf(out, "PASS Bionic mutex types/errno/canaries/4000 increments\n");
    auto timed = resolve(guest, "cordial_condition_timed");
    int timed_result = timed ? timed() : -1;
    if (timed_result) { std::fprintf(out, "FAIL condition deadlines %d\n", timed_result); return 1; }
    std::fprintf(out, "PASS realtime/monotonic deadlines/timeout errno/mutex ownership\n");
    auto condition_basics = resolve(guest, "cordial_condition_basics");
    auto release = resolve(guest, "cordial_condition_release");
    auto condition_finish = resolve(guest, "cordial_condition_finish");
    increment = resolve(guest, "cordial_condition_worker");
    if (!condition_basics || !release || !condition_finish || !increment || condition_basics()) {
        std::fprintf(out, "FAIL condition setup\n"); return 1;
    }
    ready.store(0);
    start.store(false);
    count = 0;
    for (; count < 4; ++count) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, worker, nullptr, "cordial-cond");
#else
        int error = pthread_create(&threads[count], nullptr, worker, nullptr);
#endif
        if (error) { std::fprintf(out, "FAIL condition thread creation\n"); return 1; }
    }
    start.store(true);
    result = release();
    if (result) { std::fprintf(out, "FAIL condition release %d\n", result); return 1; }
    for (int i = 0; i < count; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        if (error || value) { std::fprintf(out, "FAIL condition worker\n"); return 1; }
    }
    if (condition_finish()) {
        std::fprintf(out, "FAIL condition cleanup\n"); return 1;
    }
    std::fprintf(out, "PASS Bionic condition wait/signal/broadcast/ownership/canaries\n");
    increment = resolve(guest, "cordial_key_worker");
    auto key_finish = resolve(guest, "cordial_key_finish");
    if (!increment || !key_finish) { std::fprintf(out, "FAIL key symbols\n"); return 1; }
    ready.store(0);
    start.store(false);
    for (int i = 0; i < 4; ++i) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[i], nullptr, worker, nullptr, "cordial-key");
#else
        int error = pthread_create(&threads[i], nullptr, worker, nullptr);
#endif
        if (error) { std::fprintf(out, "FAIL key thread creation\n"); return 1; }
    }
    for (int i = 0; i < 5000 && ready.load() != 4; ++i) pause_thread();
    if (ready.load() != 4) { std::fprintf(out, "FAIL key worker readiness\n"); return 1; }
    start.store(true);
    for (int i = 0; i < 4; ++i) {
        void* value = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &value);
#else
        int error = pthread_join(threads[i], &value);
#endif
        if (error || value) { std::fprintf(out, "FAIL key worker %d\n", i); return 1; }
    }
    result = key_finish();
    if (result) { std::fprintf(out, "FAIL key cleanup %d\n", result); return 1; }
    std::fprintf(out, "PASS Bionic once/publication/key isolation/destructor rounds\n");
    auto creation = resolve(guest, "cordial_thread_creation");
    result = creation ? creation() : -1;
    if (result) { std::fprintf(out, "FAIL guest thread creation %d\n", result); return 1; }
    auto extra = resolve(guest, "cordial_thread_stack_extra");
    if (!extra) return 1;
    std::fprintf(out, "INFO first thread stack bytes above request: %d\n", extra());

    std::fprintf(out, "PASS guest thread create/attributes/stack/self/join/exit/destructors\n");
    std::fprintf(out, "PASS guest thread names/cross-thread rename/length/canaries\n");
    auto rwlock = resolve(guest, "cordial_rwlock_test");
    result = rwlock ? rwlock() : -1;
    if (result || linker::dlclose(guest)) { std::fprintf(out, "FAIL guest rwlock %d\n", result); return 1; }
    std::fprintf(out, "PASS guest rwlock shared readers/exclusive writer/trylock/canaries\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
