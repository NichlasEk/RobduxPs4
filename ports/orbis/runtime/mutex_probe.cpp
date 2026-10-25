#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <atomic>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" {
int cordial_guest_mutex_init(void*, const void*);
int cordial_guest_mutexattr_init(void*);
int cordial_guest_mutexattr_settype(void*, int);
int cordial_guest_mutexattr_destroy(void*);
int cordial_guest_mutex_destroy(void*);
int cordial_guest_mutex_lock(void*);
int cordial_guest_mutex_trylock(void*);
int cordial_guest_mutex_unlock(void*);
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
        BIND(mutex_unlock), BIND(mutexattr_init), BIND(mutexattr_settype), BIND(mutexattr_destroy)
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
    if (!passed || finish() || linker::dlclose(guest)) { std::fprintf(out, "FAIL contention or cleanup\n"); return 1; }
    std::fprintf(out, "PASS Bionic mutex types/errno/canaries/4000 increments\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
