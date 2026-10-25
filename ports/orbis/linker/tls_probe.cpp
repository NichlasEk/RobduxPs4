#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" void* cordial_emutls_get_address(void*);
static int (*step)(int, int);
static void* worker(void*) {
    return step(17, 23) == 42 && step(23, 17) == 42 ? nullptr : reinterpret_cast<void*>(1);
}
int main(int argc, char** argv) {
    FILE* report = stdout;
#ifdef CORDIAL_ORBIS
    report = std::fopen("/data/cordial-tls-probe.log", "w");
    if (!report) return 1;
#endif
    std::setvbuf(report, nullptr, _IONBF, 0);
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
