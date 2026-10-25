#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdint>
#include <climits>
extern "C" int* cordial_guest_errno();
#include <ctime>
#include <sys/time.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" int probe_timezone(void*) __asm__("sceKernelGettimezone");
#else
#include <signal.h>
#include <pthread.h>
#include <atomic>
static std::atomic<bool> finished{false};
static pthread_t sleeper;
static volatile sig_atomic_t delivered;
static void signal_handler(int){delivered=1;}
static void* interrupt(void*){
    while(!finished.load()){
        timespec pause{0,20000000};::nanosleep(&pause,nullptr);
        if(!finished.load())pthread_kill(sleeper,SIGUSR1);
    }
    return nullptr;
}
#endif
static int64_t elapsed(){
#ifdef CORDIAL_ORBIS
    return sceKernelGetProcessTime()*1000;
#else
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000LL+t.tv_nsec;
#endif
}
static int wall(timeval* t){
#ifdef CORDIAL_ORBIS
    return sceKernelGettimeofday(t);
#else
    return gettimeofday(t,nullptr);
#endif
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-clocks-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();linker::load_library("libc.so",symbols);
    timespec invalid_resolution{123,456};errno=0;
    if(clock_getres(INT_MAX,&invalid_resolution)!=-1||errno!=EINVAL||invalid_resolution.tv_sec!=123||invalid_resolution.tv_nsec!=456){
        std::fprintf(output,"FAIL native invalid clock resolution error\n");return 1;
    }
    std::fprintf(output,"PASS native invalid clock resolution rejected with EINVAL\n");
    auto null_clock=reinterpret_cast<int(*)(int,void*)>(symbols.at("clock_gettime"));
    auto null_sleep=reinterpret_cast<int(*)(const void*,void*)>(symbols.at("nanosleep"));
    *cordial_guest_errno()=77;errno=1234;
    if(null_clock(1,nullptr)!=-1||*cordial_guest_errno()!=14||errno!=1234||
       null_sleep(nullptr,&invalid_resolution)!=-1||*cordial_guest_errno()!=14||errno!=1234||
       invalid_resolution.tv_sec!=123||invalid_resolution.tv_nsec!=456){
        std::fprintf(output,"FAIL null clock/sleep errno boundary\n");return 1;
    }
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_clocks_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL clocks load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(int64_t*)>(linker::dlsym(guest,"cordial_clocks_test"));
    timeval before{},after{};struct {int west,dst;} timezone{};
#ifdef CORDIAL_ORBIS
    if(probe_timezone(&timezone))return 1;
#else
    timeval ignored{};if(gettimeofday(&ignored,&timezone))return 1;
#endif
    if(wall(&before))return 1;const int64_t start=elapsed();int64_t values[7]{};
    errno=1234;int result=run?run(values):-1;bool isolated=errno==1234;
    const int64_t duration=elapsed()-start;if(wall(&after))return 1;
    std::fprintf(output,"OBSERVE sleep_ns=%lld process_cpu_ns=%lld main_cpu_ns=%lld worker_cpu_ns=%lld native_elapsed_ns=%lld\n",(long long)values[3],(long long)values[4],(long long)values[5],(long long)values[6],(long long)duration);
    std::fprintf(output,"%s Android clocks result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated)return 1;
    if(values[0]<before.tv_sec*1000000000LL+before.tv_usec*1000||values[0]>after.tv_sec*1000000000LL+after.tv_usec*1000+1000||values[1]!=timezone.west||values[2]!=timezone.dst||duration<130000000){
        std::fprintf(output,"FAIL independent native wall/timezone/elapsed comparison\n");return 1;
    }
    std::fprintf(output,"PASS independent native wall/timezone/elapsed comparison\n");
#ifndef CORDIAL_ORBIS
    struct sigaction action{},previous{};action.sa_handler=signal_handler;sigemptyset(&action.sa_mask);
    if(sigaction(SIGUSR1,&action,&previous))return 1;
    sleeper=pthread_self();pthread_t sender;if(pthread_create(&sender,nullptr,interrupt,nullptr))return 1;
    auto interrupted=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_clocks_interrupt_test"));
    errno=1234;result=interrupted?interrupted():-1;isolated=errno==1234;
    finished.store(true);pthread_join(sender,nullptr);sigaction(SIGUSR1,&previous,nullptr);
    if(result||!isolated||!delivered){std::fprintf(output,"FAIL host interrupted Android nanosleep result=%d\n",result);return 1;}
    std::fprintf(output,"PASS host real SIGUSR1 interrupts Android nanosleep with EINTR/remainder\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android realtime/monotonic/coarse/process/thread clocks, sleep and cond deadline; no suspend clock claim\n");
    if(output!=stdout)std::fclose(output);return 0;
}
