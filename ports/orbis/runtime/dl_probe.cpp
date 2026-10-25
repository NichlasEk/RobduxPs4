#include "dl.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--symbols")) {
        for (const auto& entry : cordial::dl_symbols()) std::printf("libdl.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-dl-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    const char* path = argc > 1 ? argv[1] : "/app0/libcordial_dl_guest.so";
    linker::init();
    const char* decoy_path = argc > 3 ? argv[3] : "/app0/libcordial_dl_decoy.so";
    void* decoy = linker::dlopen(decoy_path, 2 | 256);
    if (!decoy) { std::fprintf(out, "FAIL dl decoy: %s\n", linker::dlerror()); return 1; }
    const char* next = argc > 2 ? argv[2] : "/app0/libcordial_dl_next.so";
    // DT_NEEDED resolves this already loaded SONAME, without host search paths.
    void* dependency = linker::dlopen(next, 2);
    if (!dependency) { std::fprintf(out, "FAIL dl dependency: %s\n", linker::dlerror()); return 1; }
    void* libdl = linker::dlopen("libdl.so", 2);
    if (!libdl) return 1;
    for (const auto& entry : cordial::dl_symbols()) {
        if (linker::dlsym(libdl, entry.first.c_str()) != entry.second) {
            std::fprintf(out, "FAIL registered libdl inventory mismatch\n"); return 1;
        }
    }
    linker::dlclose(libdl);
    linker::load_library("libc.so", cordial::libc_symbols());
    void* guest = linker::dlopen(path, 2);
    if (!guest) { std::fprintf(out, "FAIL dl guest: %s\n", linker::dlerror()); return 1; }
    auto test = reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest, "cordial_dl_test"));
    int result = test ? test(path) : -1;
    if (result) { std::fprintf(out, "FAIL dl guest %d\n", result); return 1; }
    if (linker::dlclose(guest) || linker::dlclose(dependency) || linker::dlclose(decoy)) return 1;
    std::fprintf(out, "PASS Android libdl/RTLD_NEXT/caller identity/phdr callbacks/address canaries\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
