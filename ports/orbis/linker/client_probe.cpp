#include <mcpelauncher/linker.h>
#include "../runtime/providers.h"
#include "../runtime/android.h"
#include "../runtime/log.h"
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-client-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    const char* path = argc > 1 ? argv[1] : "/app0/libroblox.so";
    linker::init();
    linker::load_library("libc.so", cordial::libc_symbols());
    linker::load_library("libm.so", cordial::math_symbols());
    linker::load_library("libandroid.so", cordial::android_symbols());
    linker::load_library("liblog.so", cordial::log_symbols());
    std::fprintf(out, "BEGIN client diagnostic; implemented libc/libm/Android/log providers registered\n");
    void* guest = linker::dlopen(path, 2);
    if (guest) {
        // Reaching this changes the prerequisite: constructors may have run.
        // Do not call JNI_OnLoad or treat a newly loadable client as verified.
        std::fprintf(out, "FAIL unexpected client load; bootstrap is not implemented\n");
        return 2;
    }
    const char* error = linker::dlerror();
    std::fprintf(out, "CLIENT LOAD REFUSED: %s\n", error ? error : "missing diagnostic");
    if (!error || !std::strstr(error, "library \"") || !std::strstr(error, "\" not found")) return 1;
    std::fprintf(out, "PASS client missing platform dependency reported; client NOT started\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
