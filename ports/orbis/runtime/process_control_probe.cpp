#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <sys/resource.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#ifndef CORDIAL_ORBIS
static int inject_priority=0;
extern "C" int __real_getpriority(int,unsigned);
extern "C" int __wrap_getpriority(int which,unsigned who){
    if(inject_priority==1)return -1; // Legitimate negative nice, no error.
    if(inject_priority==2){errno=ESRCH;return -1;}
    return __real_getpriority(which,who);
}
#endif
static int ignored_prctl(int,...){return 0;}
static int native_tid(){int saved=errno;
#ifdef CORDIAL_ORBIS
    int result=scePthreadGetthreadid();
#else
    int result=::gettid();
#endif
    errno=saved;return result;
}
static int native_nice(){int saved=errno;
#ifdef CORDIAL_ORBIS
    int result=-999; // Never called on Orbis: no Linux-task nice backend exists.
#else
    int result=::getpriority(PRIO_PROCESS,0);
#endif
    errno=saved;return result;
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-process-control-probe.log","w");const int orbis=1;
#else
    FILE* output=stdout;const int orbis=0;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    symbols.emplace("cordial_probe_native_tid",reinterpret_cast<void*>(&native_tid));
    symbols.emplace("cordial_probe_native_nice",reinterpret_cast<void*>(&native_nice));
    if(std::getenv("CORDIAL_PRCTL_NOOP"))symbols["prctl"]=reinterpret_cast<void*>(&ignored_prctl);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_process_control_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL process control load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_process_control_test"));
    errno=1234;int result=test?test(orbis):-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android process control result=%d native_errno_preserved=%d orbis=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,orbis);
    if(result||!isolated)return 1;
#ifndef CORDIAL_ORBIS
    auto priority=reinterpret_cast<int(*)(int,uint32_t)>(symbols.at("getpriority"));
    auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));
    inject_priority=1;*guest_errno()=77;errno=1234;
    if(priority(0,0)!=-1||*guest_errno()!=77||errno!=1234)return 1;
    inject_priority=2;*guest_errno()=77;errno=1234;
    if(priority(0,0)!=-1||*guest_errno()!=3||errno!=1234)return 1;
    inject_priority=0;
    std::fprintf(output,"PASS host native nice changes and injected negative-nice/error distinction\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android native TIDs/identity syscalls/errno; Orbis nice and futex remain unsupported\n");
    if(output!=stdout)std::fclose(output);return 0;
}
