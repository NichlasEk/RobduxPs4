#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>

static int answer() { return 42; }
static void *library;
static int reentries;
static int reenter() {
    ++reentries;
    void *symbol = linker::dlsym(library, "cordial_probe_answer");
    int (*function)() = nullptr;
    std::memcpy(&function, &symbol, sizeof(function));
    return function ? function() : -1;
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
         {"cordial_probe_reenter", reinterpret_cast<void *>(&reenter)}});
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
        if (function && function() == 42 && reentries == 1 && linker::dlclose(guest) == 0) {
            std::fprintf(report, "PASS DT_NEEDED/import/constructor reentry\n");
            std::fprintf(report, "PASS Android ELF load/relocations/constructor/call/unload\n");
        } else {
            const char *error = linker::dlerror();
            std::fprintf(report, "FAIL ELF: %s\n", error ? error : "fixture mismatch");
            result = 1;
        }
    }
    if (report != stdout) std::fclose(report);
    return result;
}
