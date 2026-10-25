#include "../runtime/media.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <chrono>
int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--symbols")) {
        for (const auto& entry : cordial::media_format_symbols()) std::printf("libmediandk.so\t%s\n", entry.first.c_str());
        return 0;
    }
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-codec-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    linker::init();
    auto symbols = cordial::media_format_symbols();
    auto codecs = cordial::codec_symbols(); symbols.insert(codecs.begin(), codecs.end());
    linker::load_library("libmediandk.so", symbols);
    linker::load_library("libc.so", cordial::libc_symbols());
    void* guest = linker::dlopen(argc > 1 ? argv[1] : "/app0/libcordial_codec_guest.so", 2);
    if (!guest) { std::fprintf(out, "FAIL codec load: %s\n", linker::dlerror()); return 1; }
    auto test = reinterpret_cast<int(*)()>(linker::dlsym(guest, "cordial_codec_test"));
    auto began=std::chrono::steady_clock::now();
    int result = test ? test() : -1;
    auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-began).count();
    if(!result && elapsed<8000){std::fprintf(out,"FAIL eight 1ms waits returned too early: %lld us\n",static_cast<long long>(elapsed));return 1;}
    if (result) { std::fprintf(out, "FAIL codec guest %d\n", result); return 1; }
    if (linker::dlclose(guest)) return 1;
    std::fprintf(out, "PASS NDK MediaCodec H264 exact YUV/PTS/EOS/flush/restart; client NOT started\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
