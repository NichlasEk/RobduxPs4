#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#include <ctime>
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#include "providers.h"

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
static std::atomic<int> errno_ready{0};
static void* errno_cells[4];
static int (*errno_guest)(int);
static int probe_native_errno(int value) {
    int previous = errno;
    if (value >= 0) errno = value;
    return previous;
}
static int probe_errno_sync(int id, void* cell) {
    errno_cells[id] = cell;
    errno_ready.fetch_add(1);
    for (int i = 0; i < 5000 && errno_ready.load() != 4; ++i) pause_thread();
    if (errno_ready.load() != 4) return 1;
    for (int i = 0; i < 4; ++i)
        if (!errno_cells[i] || (i != id && errno_cells[i] == cell)) return 2;
    return 0;
}
static void* errno_worker(void* id) {
    int result = errno_guest(static_cast<int>(reinterpret_cast<uintptr_t>(id)));
    return reinterpret_cast<void*>(static_cast<uintptr_t>(result));
}
static bool errno_test(void* guest, FILE* out) {
    void* symbol = linker::dlsym(guest, "cordial_errno_worker");
    std::memcpy(&errno_guest, &symbol, sizeof(errno_guest));
    if (!errno_guest) return false;
    pthread_t threads[4];
    int count = 0;
    for (; count < 4; ++count) {
        void* id = reinterpret_cast<void*>(static_cast<uintptr_t>(count));
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, errno_worker, id, "cordial-errno");
#else
        int error = pthread_create(&threads[count], nullptr, errno_worker, id);
#endif
        if (error) break;
    }
    bool passed = count == 4;
    for (int i = 0; i < count; ++i) {
        void* result = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], &result);
#else
        int error = pthread_join(threads[i], &result);
#endif
        if (error || result) {
            std::fprintf(out, "FAIL guest errno worker %d result=%lu join=%d\n", i,
                         static_cast<unsigned long>(reinterpret_cast<uintptr_t>(result)), error);
            passed = false;
        }
    }
    return passed;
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
    if (argc == 2 && std::strcmp(argv[1], "--symbols") == 0) {
        for (const auto& entry : cordial::libc_symbols())
            std::printf("libc.so\t%s\n", entry.first.c_str());
        for (const auto& entry : cordial::math_symbols())
            std::printf("libm.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-mutex-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    linker::init();
    linker::load_library("libc.so", cordial::libc_symbols());
    cordial::Symbols thread_symbols;
    thread_symbols.emplace("cordial_probe_clock", reinterpret_cast<void*>(&probe_clock));
    thread_symbols.emplace("cordial_probe_long_name", reinterpret_cast<void*>(&probe_long_name));
    thread_symbols.emplace("cordial_probe_native_errno", reinterpret_cast<void*>(&probe_native_errno));
    thread_symbols.emplace("cordial_probe_errno_sync", reinterpret_cast<void*>(&probe_errno_sync));
    linker::load_library("libcordial_mutex.so", thread_symbols);
    linker::load_library("libm.so", cordial::math_symbols());
    const bool fault_mode = argc == 4 && std::strcmp(argv[1], "--fortify-fault") == 0;
    const char* path = fault_mode ? argv[3] : argc > 1 ? argv[1] : "/app0/libcordial_mutex_guest.so";
    void* guest = linker::dlopen(path, 2);
    if (!guest) { std::fprintf(out, "FAIL load: %s\n", linker::dlerror()); return 1; }
    if (fault_mode) {
        void* symbol = linker::dlsym(guest, "cordial_fortify_fault");
        int (*fault)(int) = nullptr;
        std::memcpy(&fault, &symbol, sizeof(fault));
        int result = fault ? fault(std::atoi(argv[2])) : -1;
        std::fprintf(out, "FAIL fortify fault returned %d\n", result);
        return 1;
    }
    auto fortify = resolve(guest, "cordial_fortify_test");
    int fortify_result = fortify ? fortify() : -1;
    if (fortify_result) { std::fprintf(out, "FAIL fortify provider %d\n", fortify_result); return 1; }
    std::fprintf(out, "PASS fortified libc valid bounds/zero lengths/source padding/canaries\n");
    auto memory = resolve(guest, "cordial_memory_test");
    int memory_result = memory ? memory() : -1;
    if (memory_result) { std::fprintf(out, "FAIL memory provider %d\n", memory_result); return 1; }
    std::fprintf(out, "PASS libc memory/string bounds/overlap/search/sort/callbacks\n");
    if (!errno_test(guest, out)) return 1;
    std::fprintf(out, "PASS guest errno isolation/native preservation/log domain and pole errors\n");
    std::fprintf(out, "PASS log2/log10/asin/acos float/double values/domain boundaries\n");
    std::fprintf(out, "PASS fmod/remainder/remquo signs/ties/quotient bits/canaries/domain errors\n");
    auto math = resolve(guest, "cordial_math_test");
    int math_result = math ? math() : -1;
    if (math_result) { std::fprintf(out, "FAIL math provider %d\n", math_result); return 1; }
    (void)linker::dlerror();
    void* libm = linker::dlopen("libm.so", 2);
    if (!libm || linker::dlsym(libm, "powl") || !linker::dlerror()) {
        std::fprintf(out, "FAIL unsupported long double symbol accepted\n"); return 1;
    }
    linker::dlclose(libm);
    std::fprintf(out, "PASS shared math provider/rounding/split values/signed zero/NaN/infinity\n");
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
