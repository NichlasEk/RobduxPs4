#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <pthread.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif

static int answer() { return 42; }
static void *library;
static std::atomic<int> reentries{0}, destructions{0};
static void destroyed() { destructions.fetch_add(1); }
static int reenter() {
    ++reentries;
    void *symbol = linker::dlsym(library, "cordial_probe_answer");
    int (*function)() = nullptr;
    std::memcpy(&function, &symbol, sizeof(function));
    return function ? function() : -1;
}

static void pause_thread() {
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(1000);
#else
    usleep(1000);
#endif
}
struct Lifecycle {
    const char* path;
    std::atomic<int> ready{0}, opened{0}, retained{0}, phase{0};
};
struct Worker { Lifecycle* cycle; bool passed; };
static void* lifecycle_worker(void* argument) {
    auto& state = *static_cast<Worker*>(argument);
    auto& cycle = *state.cycle;
    cycle.ready.fetch_add(1);
    while (cycle.phase.load() < 1) pause_thread();
    void* first = linker::dlopen(cycle.path, 2);
    void* second = linker::dlopen(cycle.path, 2);
    state.passed = first && second;
    cycle.opened.fetch_add(1);
    while (cycle.phase.load() < 2) pause_thread();
    if (first && linker::dlclose(first)) state.passed = false;
    // A second open must keep code and constructor state alive after close.
    void* symbol = second ? linker::dlsym(second, "cordial_guest_answer") : nullptr;
    int (*function)() = nullptr;
    std::memcpy(&function, &symbol, sizeof(function));
    if (!function || function() != 42) state.passed = false;
    cycle.retained.fetch_add(1);
    while (cycle.phase.load() < 3) pause_thread();
    if (second && linker::dlclose(second)) state.passed = false;
    return nullptr;
}
static bool await_count(const std::atomic<int>& value, int target) {
    for (int i = 0; i < 5000 && value.load() != target; ++i) pause_thread();
    return value.load() == target;
}
static bool lifecycle_test(const char* path, FILE* report) {
    for (int round = 0; round < 16; ++round) {
        Lifecycle cycle{path};
        Worker states[4]{};
        pthread_t threads[4];
        const int before = reentries.load(), destroyed_before = destructions.load();
        int count = 0;
        for (; count < 4; ++count) {
            states[count].cycle = &cycle;
#ifdef CORDIAL_ORBIS
            int error = scePthreadCreate(&threads[count], nullptr, lifecycle_worker,
                                        &states[count], "cordial-loader");
#else
            int error = pthread_create(&threads[count], nullptr, lifecycle_worker, &states[count]);
#endif
            if (error) break;
        }
        bool passed = await_count(cycle.ready, count) && count == 4;
        cycle.phase.store(1);
        const bool opened = await_count(cycle.opened, count);
        passed = passed && opened && reentries.load() == before + 1 &&
                 destructions.load() == destroyed_before;
        cycle.phase.store(2);
        const bool retained = await_count(cycle.retained, count);
        passed = passed && retained && destructions.load() == destroyed_before;
        cycle.phase.store(3);
        for (int i = 0; i < count; ++i) {
#ifdef CORDIAL_ORBIS
            int error = scePthreadJoin(threads[i], nullptr);
#else
            int error = pthread_join(threads[i], nullptr);
#endif
            passed = passed && !error && states[i].passed;
        }
        passed = passed && reentries.load() == before + 1 &&
                 destructions.load() == destroyed_before + 1;
        if (!passed) {
            std::fprintf(report, "FAIL concurrent lifecycle round=%d constructors=%d destructors=%d\n",
                         round, reentries.load() - before, destructions.load() - destroyed_before);
            return false;
        }
    }
    std::fprintf(report, "PASS concurrent dlopen/dlclose 16 rounds/4 workers/reference lifetime/destructors\n");
    return true;
}

int main(int argc, char **argv) {
    FILE *report = stdout;
#ifdef CORDIAL_ORBIS
    report = std::fopen("/data/cordial-loader-probe.log", "w");
    if (!report) report = stdout;
#endif
    std::setvbuf(report, nullptr, _IONBF, 0);
    std::fprintf(report, "BEGIN loader init; Roblox not loaded\n");
    linker::init();
    const char *path = argc > 1 ? argv[1] : "/app0/libcordial_guest.so";
    void *unresolved = linker::dlopen(path, 2);
    const char *missing_dependency = linker::dlerror();
    if (unresolved || !missing_dependency || !std::strstr(missing_dependency, "libcordial_probe.so")) {
        std::fprintf(report, "FAIL missing dependency was not rejected\n");
        if (report != stdout) std::fclose(report);
        return 1;
    }
    std::fprintf(report, "PASS missing DT_NEEDED dependency rejected\n");
    library = linker::load_library("libcordial_probe.so",
        {{"cordial_probe_answer", reinterpret_cast<void *>(&answer)},
         {"cordial_probe_reenter", reinterpret_cast<void *>(&reenter)},
         {"cordial_probe_destroyed", reinterpret_cast<void *>(&destroyed)}});
    int result = 1;
    if (library) {
        void *symbol = linker::dlsym(library, "cordial_probe_answer");
        int (*function)() = nullptr;
        static_assert(sizeof(function) == sizeof(symbol), "x86-64 ABI");
        std::memcpy(&function, &symbol, sizeof(function));
        if (function && function() == 42) {
            (void)linker::dlerror();
            void *missing = linker::dlsym(library, "cordial_nonexistent_symbol");
            if (!missing && linker::dlerror()) {
                std::fprintf(report, "PASS loader symbol registration/call/missing-symbol error\n");
                result = 0;
            }
        }
    }
    if (result) {
        const char *error = linker::dlerror();
        std::fprintf(report, "FAIL loader: %s\n", error ? error : "probe mismatch");
    }
    if (!result) {
        std::fprintf(report, "BEGIN ELF load: %s\n", path);
        // Android RTLD_NOW is 2, independently of the host's dlfcn constants.
        void *guest = linker::dlopen(path, 2);
        void *symbol = guest ? linker::dlsym(guest, "cordial_guest_answer") : nullptr;
        int (*function)() = nullptr;
        std::memcpy(&function, &symbol, sizeof(function));
        if (function && function() == 42 && reentries == 1 && linker::dlclose(guest) == 0 && destructions == 1) {
            std::fprintf(report, "PASS DT_NEEDED/import/constructor reentry\n");
            if (lifecycle_test(path, report))
                std::fprintf(report, "PASS Android ELF load/relocations/constructor/call/unload\n");
            else result = 1;
        } else {
            const char *error = linker::dlerror();
            std::fprintf(report, "FAIL ELF: %s\n", error ? error : "fixture mismatch");
            result = 1;
        }
    }
    if (report != stdout) std::fclose(report);
    return result;
}
