#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <cstdlib>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" unsigned char cordial_libc_state[] __asm__("__libc");
static FILE* diagnostic;
#endif
extern "C" void* cordial_emutls_get_address(void*);
static int (*step)(int, int);
static void* worker(void*) {
    return step(17, 23) == 42 && step(23, 17) == 42 ? nullptr : reinterpret_cast<void*>(1);
}
static std::atomic<int> ready{0}, entered{0};
static std::atomic<bool> start{false}, finish{false};
static void* (*address)();
static void* shared_guest;
struct Race { int id; void* storage; bool passed; };
static void pause_thread() {
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(1000);
#else
    usleep(1000);
#endif
}
static bool allocation_stress(int id) {
    for (int round = 0; round < 64; ++round) {
        unsigned char* blocks[8]{};
        size_t sizes[8];
        bool passed = true;
        for (int slot = 0; slot < 8; ++slot) {
            sizes[slot] = 32 + ((round * 97 + slot * 313 + id * 19) % 4096);
            blocks[slot] = static_cast<unsigned char*>(std::calloc(sizes[slot], 1));
            if (!blocks[slot]) { passed = false; break; }
            for (size_t j = 0; j < sizes[slot]; ++j)
                if (blocks[slot][j]) passed = false;
            std::memset(blocks[slot], 32 + id + slot, sizes[slot]);
        }
        for (int slot = 7; slot >= 0; --slot) {
            if (!blocks[slot]) continue;
            auto* grown = static_cast<unsigned char*>(std::realloc(blocks[slot], sizes[slot] * 2));
            if (!grown) passed = false;
            else blocks[slot] = grown;
            for (size_t j = 0; j < sizes[slot]; ++j)
                if (blocks[slot][j] != 32 + id + slot) passed = false;
            std::free(blocks[slot]);
        }
        if (!passed) return false;
    }
    return true;
}
static void* concurrent_worker(void* argument) {
    auto* state = static_cast<Race*>(argument);
    ready.fetch_add(1);
    while (!start.load()) pause_thread();
    const bool allocated = allocation_stress(state->id);
    state->storage = address();
    const int value = 40 + state->id;
    state->passed = allocated && step(17, value) == 42;
    char missing[64];
    std::snprintf(missing, sizeof(missing), "cordial_missing_thread_%d", state->id);
    (void)linker::dlerror();
    state->passed = state->passed && linker::dlsym(shared_guest, missing) == nullptr;
    entered.fetch_add(1);
    // Keep every allocation alive for the distinct-address check.
    while (!finish.load()) pause_thread();
    const char* error = linker::dlerror();
    state->passed = state->passed && error && std::strstr(error, missing) && !linker::dlerror();
    for (int i = 0; i < 1000 && state->passed; ++i) {
        void* symbol = linker::dlsym(shared_guest, "cordial_tls_step");
        int (*resolved)(int, int) = nullptr;
        std::memcpy(&resolved, &symbol, sizeof(resolved));
        state->passed = resolved == step && resolved(value, value + 1) == 42 && step(value + 1, value) == 42;
    }
    return nullptr;
}
static bool concurrent_test() {
    pthread_t threads[4];
    Race states[4]{};
    int count = 0;
    for (; count < 4; ++count) {
        states[count].id = count;
#ifdef CORDIAL_ORBIS
        int error = scePthreadCreate(&threads[count], nullptr, concurrent_worker,
                                    &states[count], "cordial-tls-race");
#else
        int error = pthread_create(&threads[count], nullptr, concurrent_worker, &states[count]);
#endif
        if (error) break;
    }
    for (int i = 0; i < 5000 && ready.load() != count; ++i) pause_thread();
    bool passed = count == 4 && ready.load() == count;
#ifdef CORDIAL_ORBIS
    int state[4];
    std::memcpy(state, cordial_libc_state, sizeof(state));
    std::fprintf(diagnostic, "INFO libc live workers=%d can_thread=%d threaded=%d threads_minus_1=%d\n",
                 ready.load(), state[0], state[1], state[3]);
    passed = passed && state[3] != 0;
#endif
    start.store(true);
    for (int i = 0; i < 5000 && entered.load() != count; ++i) pause_thread();
    passed = passed && entered.load() == count;
    if (entered.load() == count) {
        for (int i = 0; i < count; ++i) {
            passed = passed && states[i].storage;
            for (int j = 0; j < i; ++j)
                passed = passed && states[i].storage != states[j].storage;
        }
    }
    (void)linker::dlerror();
    passed = passed && !linker::dlsym(shared_guest, "cordial_missing_main_thread");
    finish.store(true);
    for (int i = 0; i < count; ++i) {
#ifdef CORDIAL_ORBIS
        int error = scePthreadJoin(threads[i], nullptr);
#else
        int error = pthread_join(threads[i], nullptr);
#endif
        passed = passed && !error && states[i].passed;
    }
    const char* error = linker::dlerror();
    return passed && error && std::strstr(error, "cordial_missing_main_thread") && !linker::dlerror();
}
int main(int argc, char** argv) {
    FILE* report = stdout;
#ifdef CORDIAL_ORBIS
    report = std::fopen("/data/cordial-tls-probe.log", "w");
    if (!report) return 1;
#endif
    std::setvbuf(report, nullptr, _IONBF, 0);
#ifdef CORDIAL_ORBIS
    diagnostic = report;
#endif
    linker::init();
    const char* emulated = argc > 1 ? argv[1] : "/app0/libcordial_tls_emulated.so";
    const char* native = argc > 2 ? argv[2] : "/app0/libcordial_tls_native.so";
    // Refuse unsupported PT_TLS even when its resolver has no implementation.
    void* rejected = linker::dlopen(native, 2);
    const char* error = linker::dlerror();
    if (rejected || !error || !std::strstr(error, "native ELF TLS is unsupported")) {
        std::fprintf(report, "FAIL native TLS rejection: %s\n", error ? error : "unexpected load");
        return 1;
    }
    std::fprintf(report, "PASS native ELF TLS rejected before execution\n");
    rejected = linker::dlopen(emulated, 2);
    error = linker::dlerror();
    if (rejected || !error || !std::strstr(error, "libcordial_tls_runtime.so")) {
        std::fprintf(report, "FAIL missing emutls runtime control\n");
        return 1;
    }
    std::fprintf(report, "PASS missing emutls runtime rejected\n");
    linker::load_library("libcordial_tls_runtime.so",
        {{"__emutls_get_address", reinterpret_cast<void*>(&cordial_emutls_get_address)}});
    void* guest = linker::dlopen(emulated, 2);
    void* symbol = guest ? linker::dlsym(guest, "cordial_tls_step") : nullptr;
    std::memcpy(&step, &symbol, sizeof(step));
    symbol = guest ? linker::dlsym(guest, "cordial_tls_address") : nullptr;
    std::memcpy(&address, &symbol, sizeof(address));
    shared_guest = guest;
    if (!step || !address || !concurrent_test()) {
        std::fprintf(report, "FAIL concurrent TLS or loader symbol/error isolation\n");
        return 1;
    }
    std::fprintf(report, "PASS concurrent calloc/realloc/free 4 workers/64 rounds/8 live blocks\n");
    std::fprintf(report, "PASS four concurrent TLS threads/distinct storage/1000 rounds\n");
    std::fprintf(report, "PASS concurrent dlsym and per-thread dlerror\n");
    if (!step || step(17, 42) != 42) {
        error = linker::dlerror();
        std::fprintf(report, "FAIL main TLS: %s\n", error ? error : "values/alignment");
        return 1;
    }
    for (int i = 0; i < 2; ++i) {
        pthread_t thread;
        void* result = reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
        int created = scePthreadCreate(&thread, nullptr, worker, nullptr, "cordial-tls");
        int joined = created ? -1 : scePthreadJoin(thread, &result);
#else
        int created = pthread_create(&thread, nullptr, worker, nullptr);
        int joined = created ? -1 : pthread_join(thread, &result);
#endif
        if (created || joined || result || step(42, 42) != 42) {
            std::fprintf(report, "FAIL thread TLS %d create=%d join=%d\n", i, created, joined);
            return 1;
        }
    }
    if (linker::dlclose(guest) != 0) return 1;
    // Reloaded controls must not reuse this thread's previous value of 42.
    guest = linker::dlopen(emulated, 2);
    symbol = guest ? linker::dlsym(guest, "cordial_tls_step") : nullptr;
    std::memcpy(&step, &symbol, sizeof(step));
    if (!step || step(17, 31) != 42 || linker::dlclose(guest) != 0) {
        std::fprintf(report, "FAIL TLS reload retained state or failed to load\n");
        return 1;
    }
    std::fprintf(report, "PASS TLS unload/reload resets guest values\n");
    std::fprintf(report, "PASS emulated TLS initial/zero/alignment/thread isolation\n");
    if (report != stdout) std::fclose(report);
    return 0;
}
