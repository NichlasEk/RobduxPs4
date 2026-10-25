#include "media.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--symbols")) {
        for (const auto& entry : cordial::media_format_symbols()) std::printf("libmediandk.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-media-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    linker::init();
    void* media = linker::load_library("libmediandk.so", cordial::media_format_symbols());
    if (linker::dlsym(media, "AMediaCodec_createDecoderByType") || !linker::dlerror()) return 1;
    linker::load_library("libc.so", cordial::libc_symbols());
    void* guest = linker::dlopen(argc > 1 ? argv[1] : "/app0/libcordial_media_guest.so", 2);
    if (!guest) { std::fprintf(out, "FAIL media load: %s\n", linker::dlerror()); return 1; }
    auto test = reinterpret_cast<int(*)()>(linker::dlsym(guest, "cordial_media_test"));
    int result = test ? test() : -1;
    if (result) { std::fprintf(out, "FAIL media guest %d\n", result); return 1; }
    if (linker::dlclose(guest)) return 1;
    std::fprintf(out, "PASS media format types/copies/replacement/output canaries; codecs unavailable\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
