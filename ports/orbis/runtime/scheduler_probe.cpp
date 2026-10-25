#include "providers.h"
#include <mcpelauncher/linker.h>
#include <atomic>
#include <cstdio>
#include <cerrno>
static std::atomic<unsigned> calls{0};
#ifdef CORDIAL_ORBIS
extern "C" void __real_scePthreadYield();
extern "C" void __wrap_scePthreadYield(){calls.fetch_add(1);__real_scePthreadYield();}
#else
static bool inject_error=false;
extern "C" int __real_sched_yield();
extern "C" int __wrap_sched_yield(){
    calls.fetch_add(1);
    if(inject_error){errno=EAGAIN;return -1;}
    return __real_sched_yield();
}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-scheduler-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_scheduler_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL scheduler load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_scheduler_test"));
    unsigned before=calls.load();int result=test?test():-1;unsigned observed=calls.load()-before;
    std::fprintf(output,"%s Android scheduler result=%d native_calls=%u\n",result||observed!=1024?"FAIL":"PASS",result,observed);
    if(result||observed!=1024)return 1;
    // Verify the adapter's direct native errno boundary independently of the
    // guest thread workers. The count wrapper always invokes the real backend.
    auto yield=reinterpret_cast<int(*)()>(symbols.at("sched_yield"));
    errno=1234;if(yield()||errno!=1234)return 1;
#ifndef CORDIAL_ORBIS
    auto failure=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_scheduler_error_test"));
    inject_error=true;errno=1234;result=failure?failure():-1;inject_error=false;
    if(result||errno!=1234)return 1;
    std::fprintf(output,"PASS host injected native yield failure maps EAGAIN and preserves native errno\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android sched_yield invokes native backend 1024 times across four threads; no fairness claim\n");
    if(output!=stdout)std::fclose(output);return 0;
}
