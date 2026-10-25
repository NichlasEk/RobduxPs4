#include "android.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-asset-audit.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    const char* apk = argc > 1 ? argv[1] : "/app0/assets.apk";
    FILE* manifest = std::fopen(argc > 2 ? argv[2] : "/app0/assets.manifest", "r");
    if (!manifest || !cordial::android_open_apk(apk)) return 1;
    linker::init();
    linker::load_library("libandroid.so", cordial::android_symbols());
    void* guest = linker::dlopen(argc > 3 ? argv[3] : "/app0/libcordial_asset_audit.so", 2);
    if (!guest) { std::fprintf(out, "FAIL asset audit load: %s\n", linker::dlerror()); return 1; }
    auto audit = reinterpret_cast<int(*)(const char*, uint64_t, uint32_t)>(linker::dlsym(guest, "cordial_asset_audit"));
    if (!audit) return 1;
    char line[8192], encoded[8001], name[4001];
    unsigned count = 0;
    unsigned long long total = 0;
    while (std::fgets(line, sizeof(line), manifest)) {
        unsigned long long length = 0;
        unsigned crc = 0;
        char extra;
        if (!std::strchr(line, '\n') || std::sscanf(line, "%llu %x %8000s %c", &length, &crc, encoded, &extra) != 3) return 1;
        size_t n = std::strlen(encoded);
        if (!n || (n & 1)) return 1;
        for (size_t i = 0; i < n; i += 2) {
            int high = hex(encoded[i]), low = hex(encoded[i + 1]);
            if (high < 0 || low < 0 || !(high | low)) return 1;
            name[i / 2] = static_cast<char>(high * 16 + low);
        }
        name[n / 2] = 0;
        int result = audit(name, length, crc);
        if (result) { std::fprintf(out, "FAIL asset audit index=%u code=%d\n", count, result); return 1; }
        ++count;
        total += length;
    }
    if (std::ferror(manifest) || !count) return 1;
    std::fclose(manifest);
    if (linker::dlclose(guest)) return 1;
    std::fprintf(out, "PASS APK asset guest readback: count=%u bytes=%llu; client NOT started\n", count, total);
    if (out != stdout) std::fclose(out);
    return 0;
}
