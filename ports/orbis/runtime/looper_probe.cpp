#include "android.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <pthread.h>
#include <unistd.h>
#include <ctime>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static int (*test)();
static int make_pipe(int* ends){int saved=errno;int result=::pipe(ends);errno=saved;return result;}
static int fd_count(){int saved=errno,count=0;for(int fd=0;fd<256;++fd)if(::fcntl(fd,F_GETFD)>=0)++count;errno=saved;return count;}
static double milliseconds(){
#ifdef CORDIAL_ORBIS
    return sceKernelGetProcessTime()/1000.0;
#else
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1000000.0;
#endif
}
static void delay(){
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(50000);
#else
    usleep(50000);
#endif
}
static void* worker(void*){
    errno=1234;int result=test();
    auto snapshots=cordial::looper_snapshots();
    if(!result&&(snapshots.size()!=1||!snapshots[0].polls||snapshots[0].callbacks!=2||snapshots[0].timeouts<3||!snapshots[0].wakes||snapshots[0].registrations))result=-3;
    if(!result){
        auto symbols=cordial::looper_symbols();
        auto poll=reinterpret_cast<int(*)(int,int*,int*,void**)>(symbols.at("ALooper_pollOnce"));
        auto current=reinterpret_cast<void*(*)()>(symbols.at("ALooper_forThread"));
        auto wake=reinterpret_cast<void(*)(void*)>(symbols.at("ALooper_wake"));
        auto sleeps=[](){return cordial::looper_snapshots()[0].idle_sleeps;};
        // Earlier registration removals leave a wake pending. Drain it explicitly.
        wake(current());if(poll(0,nullptr,nullptr,nullptr)!=-1)result=-9;
        const auto before=sleeps();
        for(int i=0;i<128;++i)if(poll(0,nullptr,nullptr,nullptr)!=-3)result=-10;
        if(sleeps()!=before)result=-11; // Off by default, even after a long empty burst.
        cordial::set_looper_idle_backoff(true);
        for(int i=0;i<128;++i)if(poll(0,nullptr,nullptr,nullptr)!=-3)result=-12;
        if(sleeps()!=before+64)result=-13;
        wake(current());if(poll(0,nullptr,nullptr,nullptr)!=-1)result=-14;
        const auto reset=sleeps();
        for(int i=0;i<64;++i)if(poll(0,nullptr,nullptr,nullptr)!=-3)result=-15;
        if(sleeps()!=reset)result=-16; // A wake resets the empty streak.
        if(poll(1,nullptr,nullptr,nullptr)!=-3||sleeps()!=reset)result=-17;
        cordial::set_looper_idle_backoff(false);
        for(int i=0;i<128;++i)if(poll(0,nullptr,nullptr,nullptr)!=-3)result=-18;
        if(sleeps()!=reset)result=-19;
    }
    if(!result&&errno!=1234)result=-2;
    return reinterpret_cast<void*>(static_cast<intptr_t>(result));
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-looper-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libandroid.so",cordial::android_symbols());
    auto libc=cordial::libc_symbols();
    libc.emplace("cordial_looper_pipe",reinterpret_cast<void*>(&make_pipe));
    libc.emplace("cordial_looper_fd_count",reinterpret_cast<void*>(&fd_count));
    libc.emplace("cordial_looper_milliseconds",reinterpret_cast<void*>(&milliseconds));
    libc.emplace("cordial_looper_delay",reinterpret_cast<void*>(&delay));
    linker::load_library("libc.so",libc);
    void* library=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_looper_guest.so",2);
    if(!library){std::fprintf(output,"FAIL looper load %s\n",linker::dlerror());return 1;}
    test=reinterpret_cast<int(*)()>(linker::dlsym(library,"cordial_looper_test"));if(!test)return 1;
    const int before=fd_count();
    for(int i=0;i<4;++i){
        pthread_t thread;void* result=nullptr;
#ifdef CORDIAL_ORBIS
        int error=scePthreadCreate(&thread,nullptr,worker,nullptr,"looper-test");
        if(!error)error=scePthreadJoin(thread,&result);
#else
        int error=pthread_create(&thread,nullptr,worker,nullptr);
        if(!error)error=pthread_join(thread,&result);
#endif
        if(error||result||fd_count()!=before||!cordial::looper_snapshots().empty()){std::fprintf(output,"FAIL looper run %d line %ld thread %d fds %d/%d\n",i,reinterpret_cast<intptr_t>(result),error,fd_count(),before);return 1;}
    }
    if(linker::dlclose(library))return 1;
    std::fprintf(output,"PASS Android looper TLS/refcounts/poll/wake/FD callbacks/replacement/HUP/NVAL; four lifecycles without FD leaks; gated idle sleeps and wake reset\n");
    if(output!=stdout)std::fclose(output);return 0;
}
