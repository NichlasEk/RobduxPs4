#include "gl_bridge.h"
#include "../runtime/providers.h"
extern "C" {
#include "ps4gl.h"
}
#include <mcpelauncher/linker.h>
#include <cstdio>
int main() {
    FILE* out=std::fopen("/data/cordial-gl-probe.log","w");if(!out)return 1;
    std::setvbuf(out,nullptr,_IONBF,0);
    int setup=cordial_gl_start(out);if(setup){std::fprintf(out,"FAIL GL setup %d\n",setup);return 1;}
    linker::init();
    auto symbols=cordial::gl_symbols();
#define GL_SYMBOL(name) if(!symbols.count(#name)){std::fprintf(out,"FAIL GL missing %s\n",#name);return 1;}
#include "gl_symbols.inc"
#undef GL_SYMBOL
    if(!symbols.count("glReleaseShaderCompiler") || !ps4glGetProcAddress("glReleaseShaderCompiler"))return 1;
    linker::load_library("libGLESv2.so",symbols);
    void* guest=linker::dlopen("/app0/libcordial_gl_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL GL guest load: %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_gl_test"));
    int result=run?run():-1;std::fprintf(out,"%s NDK GLES draw/readback result=%d\n",result?"FAIL":"PASS",result);
    auto pixels=static_cast<unsigned char*>(linker::dlsym(guest,"cordial_gl_observed"));
    if(pixels)for(int i=0;i<2;++i)std::fprintf(out,"PIXELS frame=%d center=%u,%u,%u,%u corner=%u,%u,%u,%u\n",i,
        pixels[i*8],pixels[i*8+1],pixels[i*8+2],pixels[i*8+3],pixels[i*8+4],pixels[i*8+5],pixels[i*8+6],pixels[i*8+7]);
    if(result)return 1;
    auto ctx=ps4glCurrentContext();
    auto texture=ps4glTextureAtUnit(ctx,0);
    if(!texture || texture->min_filter!=GL_NEAREST || texture->mag_filter!=GL_NEAREST ||
       texture->wrap_s!=GL_CLAMP_TO_EDGE || ctx->clear_depth!=.375f) {
        std::fprintf(out,"FAIL GLES float adapter native state\n");return 1;
    }
    std::fprintf(out,"PASS GLES float adapters: native depth/filter/wrap state\n");
    if(linker::dlclose(guest))return 1;
    int stopped=cordial_gl_stop();if(stopped){std::fprintf(out,"FAIL GL teardown %d\n",stopped);return 1;}
    std::fprintf(out,"PASS Android GLES shader/triangle/two-frame GPU pixels/canaries; client NOT started\n");
    std::fclose(out);return 0;
}
