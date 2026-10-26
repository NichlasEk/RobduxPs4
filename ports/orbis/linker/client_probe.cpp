#include <mcpelauncher/linker.h>
#include "../runtime/providers.h"
#include "../runtime/dl.h"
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
#include <map>
#include <set>
#include <string>

int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-client-probe.log", "w");
    if (!out) return 1;
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
    const char* path = argc > 1 ? argv[1] : "/app0/libroblox.so";
    linker::init();
    std::map<std::string,std::set<std::string>> providers;
    void* libdl=linker::dlopen("libdl.so",2);
    if(!libdl)return 1;
    for(const auto& symbol:cordial::dl_symbols()){
        if(linker::dlsym(libdl,symbol.first.c_str())!=symbol.second)return 1;
        providers[symbol.first].insert("libdl.so");
    }
    if(linker::dlclose(libdl))return 1;
    auto register_library=[&](const char* name,const cordial::Symbols& symbols){
        void* handle=linker::load_library(name,symbols);
        if(handle)for(const auto& symbol:symbols)providers[symbol.first].insert(name);
        return handle;
    };
    cordial::syslog_default_tag(argc?argv[0]:nullptr);
    auto libc=cordial::libc_symbols();
    auto syslogs=cordial::syslog_symbols();libc.insert(syslogs.begin(),syslogs.end());
    auto jumps=cordial::jump_symbols();libc.insert(jumps.begin(),jumps.end());
    auto signals=cordial::signal_symbols();libc.insert(signals.begin(),signals.end());
    auto stdio=cordial::stdio_symbols();libc.insert(stdio.begin(),stdio.end());
    register_library("libc.so",libc);
    register_library("libm.so", cordial::math_symbols());
    register_library("libandroid.so", cordial::android_symbols());
    register_library("liblog.so", cordial::log_symbols());
    auto media=cordial::media_format_symbols();auto codecs=cordial::codec_symbols();
    media.insert(codecs.begin(),codecs.end());
    register_library("libmediandk.so", media);
    // Match upstream EMPTY_LIBRARIES: OpenMAXAL contributes no static imports
    // in the inspected client. Keep the dependency discoverable, but expose no
    // media entry points and verify runtime feature lookup still fails.
    void* openmax = register_library("libOpenMAXAL.so", {});
    if (!openmax || linker::dlsym(openmax, "xaCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        std::fprintf(out, "FAIL unsupported OpenMAXAL engine lookup contract\n");
        return 1;
    }
    std::fprintf(out, "PASS OpenMAXAL dependency present; xaCreateEngine unavailable\n");
    // This inspected APK has no static OpenSL imports. Keep dynamic feature
    // discovery honest until there is a native audio backend.
    void* opensl = register_library("libOpenSLES.so", {});
    if (!opensl || linker::dlsym(opensl,"slCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        std::fprintf(out,"FAIL unsupported OpenSLES engine lookup contract\n");return 1;
    }
    std::fprintf(out,"PASS OpenSLES dependency present; slCreateEngine unavailable\n");
#ifdef CORDIAL_NATIVE_GL
    if (cordial_egl_attach(out)) return 1;
    auto graphics = cordial::gl_symbols();
    void* gles = register_library("libGLESv2.so", graphics);
    if (!register_library("libEGL.so",cordial::egl_symbols())) return 1;
    std::fprintf(out,"PASS bounded native EGL/native-window providers registered; client Surface not created\n");
    if (!gles || !linker::dlsym(gles,"glGetActiveUniform")) return 1;
    if (!linker::dlsym(gles,"glGenRenderbuffers") || !linker::dlsym(gles,"glGenerateMipmap") || linker::dlerror()) {
        std::fprintf(out,"FAIL shared GLES renderbuffer lookup\n");return 1;
    }
    std::fprintf(out,"PASS native GLES provider registered: %zu entries; renderbuffers registered\n",graphics.size());
#endif
#ifdef CORDIAL_ORBIS
    // Capture the registrations from this exact executable, not a source grep.
    // This is availability metadata, not evidence that an import can execute.
    FILE* inventory=std::fopen("/data/cordial-client-providers.tsv","w");
    if(!inventory)return 1;
    bool written=true;
    for(const auto& symbol:providers)for(const auto& library:symbol.second)
        if(std::fprintf(inventory,"%s\t%s\n",symbol.first.c_str(),library.c_str())<0)written=false;
    if(std::fclose(inventory)||!written)return 1;
    std::fprintf(out,"PASS provider inventory written: %zu distinct symbols\n",providers.size());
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
    if (!std::strstr(error,"cannot locate symbol \"strtold_l\"")) return 1;
    if (cordial_egl_detach()) return 1;
#else
    if (!std::strstr(error,"library \"libGLESv2.so\" not found")) return 1;
#endif
    std::fprintf(out, "PASS client missing platform prerequisite reported; client NOT started\n");
    if (out != stdout) std::fclose(out);
    return 0;
}
