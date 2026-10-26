#include <mcpelauncher/linker.h>
#include "../runtime/providers.h"
#include "../runtime/jump.h"
#include "../runtime/signals.h"
#include "../runtime/android.h"
#include "../runtime/log.h"
#include "../runtime/media.h"
#ifdef CORDIAL_NATIVE_GL
#include "gl_bridge.h"
#include "egl_abi.h"
#endif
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
    auto libc=cordial::libc_symbols();
    auto jumps=cordial::jump_symbols();libc.insert(jumps.begin(),jumps.end());
    auto signals=cordial::signal_symbols();libc.insert(signals.begin(),signals.end());
    auto stdio=cordial::stdio_symbols();libc.insert(stdio.begin(),stdio.end());
    linker::load_library("libc.so",libc);
    linker::load_library("libm.so", cordial::math_symbols());
    linker::load_library("libandroid.so", cordial::android_symbols());
    linker::load_library("liblog.so", cordial::log_symbols());
    auto media=cordial::media_format_symbols();auto codecs=cordial::codec_symbols();
    media.insert(codecs.begin(),codecs.end());
    linker::load_library("libmediandk.so", media);
    // Match upstream EMPTY_LIBRARIES: OpenMAXAL contributes no static imports
    // in the inspected client. Keep the dependency discoverable, but expose no
    // media entry points and verify runtime feature lookup still fails.
    void* openmax = linker::load_library("libOpenMAXAL.so", {});
    if (!openmax || linker::dlsym(openmax, "xaCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        std::fprintf(out, "FAIL unsupported OpenMAXAL engine lookup contract\n");
        return 1;
    }
    std::fprintf(out, "PASS OpenMAXAL dependency present; xaCreateEngine unavailable\n");
    // This inspected APK has no static OpenSL imports. Keep dynamic feature
    // discovery honest until there is a native audio backend.
    void* opensl = linker::load_library("libOpenSLES.so", {});
    if (!opensl || linker::dlsym(opensl,"slCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        std::fprintf(out,"FAIL unsupported OpenSLES engine lookup contract\n");return 1;
    }
    std::fprintf(out,"PASS OpenSLES dependency present; slCreateEngine unavailable\n");
#ifdef CORDIAL_NATIVE_GL
    if (cordial_egl_attach(out)) return 1;
    auto graphics = cordial::gl_symbols();
    void* gles = linker::load_library("libGLESv2.so", graphics);
    if (!linker::load_library("libEGL.so",cordial::egl_symbols())) return 1;
    std::fprintf(out,"PASS bounded native EGL/native-window providers registered; client Surface not created\n");
    if (!gles || !linker::dlsym(gles,"glGetActiveUniform")) return 1;
    if (!linker::dlsym(gles,"glGenRenderbuffers") || !linker::dlsym(gles,"glGenerateMipmap") || linker::dlerror()) {
        std::fprintf(out,"FAIL shared GLES renderbuffer lookup\n");return 1;
    }
    std::fprintf(out,"PASS native GLES provider registered: %zu entries; renderbuffers registered\n",graphics.size());
#endif
    std::fprintf(out, "BEGIN client diagnostic; implemented libc/libm/Android/log/media/codec providers registered; H264 byte buffers only\n");
    void* guest = linker::dlopen(path, 2);
    if (guest) {
        // Reaching this changes the prerequisite: constructors may have run.
        // Do not call JNI_OnLoad or treat a newly loadable client as verified.
        std::fprintf(out, "FAIL unexpected client load; bootstrap is not implemented\n");
        return 2;
    }
    const char* error = linker::dlerror();
    std::fprintf(out, "CLIENT LOAD REFUSED: %s\n", error ? error : "missing diagnostic");
    if (!error) return 1;
#ifdef CORDIAL_NATIVE_GL
    if (!std::strstr(error,"cannot locate symbol \"pthread_attr_setschedparam\"")) return 1;
    if (cordial_egl_detach()) return 1;
#else
    if (!std::strstr(error,"library \"libGLESv2.so\" not found")) return 1;
#endif
    std::fprintf(out, "PASS client missing platform prerequisite reported; client NOT started\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
