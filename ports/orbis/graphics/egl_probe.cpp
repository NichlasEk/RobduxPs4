#include "egl_abi.h"
#include "gl_bridge.h"
#include "../runtime/providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <orbis/libkernel.h>
static void* wrong_owner(void* data) {
    auto display=reinterpret_cast<EGLDisplay(*)(void*)>(cordial_egl_proc("eglGetDisplay"));
    auto error=reinterpret_cast<EGLint(*)()>(cordial_egl_proc("eglGetError"));
    auto current=reinterpret_cast<EGLContext(*)()>(cordial_egl_proc("eglGetCurrentContext"));
    *static_cast<int*>(data)=!display(nullptr) && error()==EGL_BAD_ACCESS && error()==EGL_SUCCESS && !current();
    return nullptr;
}
struct Transfer {int (*run)(void*);void* window;FILE* log;int result=-1;};
static void* render_owner(void* opaque){
    auto* transfer=static_cast<Transfer*>(opaque);
    auto display=reinterpret_cast<EGLDisplay(*)(void*)>(cordial_egl_proc("eglGetDisplay"));
    if(!display(nullptr))return nullptr;
    int refused=0;OrbisPthread other;
    if(scePthreadCreate(&other,nullptr,wrong_owner,&refused,"egl-contender")||scePthreadJoin(other,nullptr)||!refused)return nullptr;
    int result=transfer->run?transfer->run(transfer->window):-1;
    // After a full terminate/unbind the acquired owner can release resources.
    if(!result && cordial_egl_detach())result=-2;
    transfer->result=result;
    return nullptr;
}
int main() {
    FILE* out=std::fopen("/data/cordial-egl-probe.log","w");if(!out)return 1;
    std::setvbuf(out,nullptr,_IONBF,0);
    cordial_egl_trace(1);
    if(cordial_egl_attach(out))return 1;
    int thread_ok=0;OrbisPthread thread;
    if(scePthreadCreate(&thread,nullptr,wrong_owner,&thread_ok,"cordial-egl-owner") ||
       scePthreadJoin(thread,nullptr) || !thread_ok)return 1;
    auto error=reinterpret_cast<EGLint(*)()>(cordial_egl_proc("eglGetError"));
    if(error()!=EGL_SUCCESS)return 1;
    std::fprintf(out,"PASS EGL wrong-thread refusal and isolated/reset error state\n");
    linker::init();
    linker::load_library("libGLESv2.so",cordial::gl_symbols());
    linker::load_library("libEGL.so",cordial::egl_symbols());
    void* guest=linker::dlopen("/app0/libcordial_egl_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL EGL guest load: %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(void*)>(linker::dlsym(guest,"cordial_egl_test"));
    Transfer transfer{run,cordial_egl_native_window(),out};
    if(!transfer.window||cordial_egl_release_owner())return 1;
    if(scePthreadCreate(&thread,nullptr,render_owner,&transfer,"egl-render-owner")||scePthreadJoin(thread,nullptr))return 1;
    int result=transfer.result;
    std::fprintf(out,"%s EGL explicit bootstrap handoff and exclusive render-thread ownership\n",result?"FAIL":"PASS");
    std::fprintf(out,"%s NDK EGL lifecycle/GPU result=%d\n",result?"FAIL":"PASS",result);
    std::fprintf(out,"EGL native presentations=%u\n",cordial_egl_presentations());
    if(result || cordial_egl_presentations()!=2 || linker::dlclose(guest))return 1;
    std::fprintf(out,"PASS Android EGL window/context/deferred deletion/GPU; client NOT started\n");
    std::fclose(out);return 0;
}
