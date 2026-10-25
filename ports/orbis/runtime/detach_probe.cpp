#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static int native_detached(uint64_t id){
    pthread_t thread;static_assert(sizeof(thread)==sizeof(id));std::memcpy(&thread,&id,sizeof(id));
    pthread_attr_t attr;int state=-1;
#ifdef CORDIAL_ORBIS
    if(scePthreadAttrInit(&attr))return -1;
    int e=scePthreadAttrGet(thread,&attr);
    if(!e)e=scePthreadAttrGetdetachstate(&attr,&state);
    int cleanup=scePthreadAttrDestroy(&attr);
#else
    int e=pthread_getattr_np(thread,&attr);if(e)return -1;
    e=pthread_attr_getdetachstate(&attr,&state);int cleanup=pthread_attr_destroy(&attr);
#endif
    return e||cleanup?-1:state==PTHREAD_CREATE_DETACHED;
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-detach-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    symbols.emplace("cordial_probe_native_detached",reinterpret_cast<void*>(&native_detached));
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_detach_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL detach load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_detach_test"));
    int result=test?test():-1;
    std::fprintf(output,"%s Android detach result=%d\n",result?"FAIL":"PASS",result);
    if(result)return 1;
    // Retain the fixture mapping/key until process exit; no unsafe dlclose.
    std::fprintf(output,"PASS Android parent/self/attribute detach, native state and TLS destructors; DSO retained\n");
    if(output!=stdout)std::fclose(output);return 0;
}
