#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <signal.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#ifndef CORDIAL_ORBIS
#include <sys/sysinfo.h>
static int inject_sysinfo;
extern "C" int __real_sysinfo(struct sysinfo*);
extern "C" int __wrap_sysinfo(struct sysinfo* out){
    if(!inject_sysinfo)return __real_sysinfo(out);
    if(inject_sysinfo==2){errno=EIO;return -1;}
    *out={};out->uptime=0x100000001L;
    for(unsigned i=0;i<3;++i)out->loads[i]=0x200000001UL+i;
    out->totalram=0x300000001UL;out->freeram=0x300000000UL;
    out->sharedram=17;out->bufferram=19;out->totalswap=0x400000001UL;out->freeswap=0x400000000UL;
    out->procs=60000;out->totalhigh=23;out->freehigh=11;out->mem_unit=4096;return 0;
}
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
    auto info=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_sysinfo_test"));
    if(!info)return 1;
    errno=1234;int info_result=info(orbis);
    if(info_result||errno!=1234){std::fprintf(output,"FAIL sysinfo fixture=%d\n",info_result);return 1;}
#ifndef CORDIAL_ORBIS
    for(int mode=1;mode<=2;++mode){inject_sysinfo=mode;errno=1234;info_result=info(mode+1);
        if(info_result||errno!=1234){std::fprintf(output,"FAIL sysinfo injected fixture=%d\n",info_result);return 1;}}
    inject_sysinfo=0;
#endif
    std::fprintf(output,"PASS sysinfo ABI/canaries/atomic output/errno; native unavailable=%d\n",orbis);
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
    auto wait_test=reinterpret_cast<int(*)(int,int)>(linker::dlsym(guest,"cordial_waitpid_test"));
    if(!wait_test)return 1;
#ifdef CORDIAL_ORBIS
    errno=1234;result=wait_test(-1,5);
    if(result||errno!=1234){std::fprintf(output,"FAIL native wait boundary %d\n",result);return 1;}
    std::fprintf(output,"PASS native waitpid explicitly ENOSYS; status/errno preserved; no child wait claimed\n");
#else
    auto reap=[](pid_t child){
        int status=0;pid_t result=::waitpid(child,&status,WNOHANG);
        if(result==0){::kill(child,SIGKILL);while(::waitpid(child,&status,0)<0 && errno==EINTR){}}
    };
    for(int scenario=0;scenario<3;++scenario){
        int fds[2];if(::pipe(fds))return 1;
        pid_t child=::fork();
        if(child<0){::close(fds[0]);::close(fds[1]);return 1;}
        if(!child){::close(fds[1]);char byte;while(::read(fds[0],&byte,1)<0 && errno==EINTR){}::_exit(scenario==2?17:42);}
        ::close(fds[0]);
        errno=1234;result=wait_test(child,0);bool preserved=errno==1234;
        if(scenario==1)::kill(child,SIGTERM);
        ::close(fds[1]);
        if(!result && preserved){errno=1234;result=wait_test(child,scenario==0?1:scenario==1?2:4);preserved=errno==1234;}
        if(!result && preserved){errno=1234;result=wait_test(child,3);preserved=errno==1234;}
        reap(child);
        if(result||!preserved){std::fprintf(output,"FAIL host wait scenario=%d result=%d errno_preserved=%d\n",scenario,result,preserved);return 1;}
    }
    std::fprintf(output,"PASS host waitpid real child pending/exit/signal/null-status/reap/ECHILD; status/errno preserved\n");
#endif
    auto trace_test=reinterpret_cast<int(*)(int,long*,int)>(linker::dlsym(guest,"cordial_ptrace_test"));
    if(!trace_test)return 1;
#ifdef CORDIAL_ORBIS
    errno=1234;result=trace_test(-1,nullptr,4);
    if(result||errno!=1234){std::fprintf(output,"FAIL native ptrace boundary %d\n",result);return 1;}
    std::fprintf(output,"PASS native ptrace ENOSYS; output/errno preserved; no tracing claimed\n");
#else
    long words[2]={0x123456789abcdefL,-1};
    pid_t traced=::fork();if(traced<0)return 1;
    if(!traced){
        if(trace_test(0,nullptr,0))::_exit(90);
        ::raise(SIGSTOP);
        // Read memory again after the parent wrote through the tracing API.
        ::_exit(*static_cast<volatile long*>(words)==0x23456789abcdef1L?42:91);
    }
    int traced_status=0;pid_t waited;
    do{waited=::waitpid(traced,&traced_status,0);}while(waited<0 && errno==EINTR);
    bool trace_ok=waited==traced && WIFSTOPPED(traced_status) && WSTOPSIG(traced_status)==SIGSTOP;
    if(trace_ok){errno=1234;result=trace_test(traced,words,1);trace_ok=!result&&errno==1234;}
    if(trace_ok){errno=1234;result=trace_test(traced,nullptr,2);trace_ok=!result&&errno==1234;}
    if(!trace_ok && waited==traced && WIFSTOPPED(traced_status))::kill(traced,SIGKILL);
    if(waited==traced && WIFSTOPPED(traced_status)){
        do{waited=::waitpid(traced,&traced_status,0);}while(waited<0 && errno==EINTR);
        trace_ok=trace_ok && waited==traced && WIFEXITED(traced_status) && WEXITSTATUS(traced_status)==42;
    }
    if(!trace_ok){std::fprintf(output,"FAIL host ptrace child result=%d status=%d\n",result,traced_status);return 1;}
    errno=1234;result=trace_test(traced,words,3);
    if(result||errno!=1234){std::fprintf(output,"FAIL host ptrace missing child %d\n",result);return 1;}
    std::fprintf(output,"PASS host ptrace own child trace/peek including -1/poke/readback/continue/exit/ESRCH; errno preserved\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android native TIDs/identity syscalls/errno; futex compare mismatch; Orbis nice remains unsupported\n");
    if(output!=stdout)std::fclose(output);return 0;
}
