#include "api.h"
#include <cstdio>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <ctime>
#include <cstdlib>
#include <atomic>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static bool force_level=false;
extern "C" int __real_cordial_shim_epoll_ctl(int,int,int,CordialEpollEvent*);
extern "C" int __wrap_cordial_shim_epoll_ctl(int eq,int op,int fd,CordialEpollEvent* event) {
    if(event && force_level) {
        auto copy=*event;copy.events&=~0x80000000u;return __real_cordial_shim_epoll_ctl(eq,op,fd,&copy);
    }
    return __real_cordial_shim_epoll_ctl(eq,op,fd,event);
}
static FILE* output;
static std::atomic<unsigned> started{0};
static void* cycle(void*) {
    started.fetch_add(1);
    while(started.load()!=4) {}
    for(unsigned i=0;i<16;++i) {
        int eq=cordial_shim_epoll_create(1),fd[2];
        if(eq<0 || pipe(fd))return reinterpret_cast<void*>(1);
        CordialEpollEvent event{1,0xa000000000000000ULL+i},ready{};
        if(cordial_shim_epoll_ctl(eq,1,fd[0],&event) || write(fd[1],"z",1)!=1 ||
           cordial_shim_epoll_wait(eq,&ready,1,0)!=1 || ready.events!=1 || ready.data!=event.data)
            return reinterpret_cast<void*>(2);
        if(epoll_shim_close(fd[0]) || epoll_shim_close(fd[1]) || epoll_shim_close(eq))return reinterpret_cast<void*>(3);
    }
    return nullptr;
}
static uint64_t micros() {
#ifdef CORDIAL_ORBIS
    return sceKernelGetProcessTime();
#else
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000ULL+t.tv_nsec/1000;
#endif
}
static void* writer(void* p) {
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(50000);
#else
    usleep(50000);
#endif
    return write(static_cast<int>(reinterpret_cast<intptr_t>(p)),"x",1)==1?nullptr:reinterpret_cast<void*>(1);
}
#define CHECK(x) do { if(!(x)){std::fprintf(output,"FAIL native epoll line %d errno=%d\n",__LINE__,errno);return 1;} } while(0)
int main() {
#ifdef CORDIAL_ORBIS
    output=std::fopen("/data/cordial-epoll-native.log","w");
#else
    output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
#ifdef CORDIAL_ORBIS
    if(FILE* control=std::fopen("/app0/epoll-force-level","r")){force_level=true;std::fclose(control);}
#else
    force_level=std::getenv("CORDIAL_EPOLL_FORCE_LEVEL")!=nullptr;
#endif
    static_assert(sizeof(CordialEpollEvent)==12);
    CHECK(cordial_shim_epoll_create(0)==-1 && errno==EINVAL);
    CHECK(cordial_shim_epoll_create1(1)==-1 && errno==EINVAL);
    errno=77;int eq=cordial_shim_epoll_create1(O_CLOEXEC);CHECK(eq>=0 && errno==77);
    CHECK(fcntl(eq,F_GETFD)==FD_CLOEXEC);
    int fds[2];CHECK(pipe(fds)==0);
    struct { uint64_t before;CordialEpollEvent events[2];uint64_t after; } output_events{123,{},456};
    auto* events=output_events.events;
    CordialEpollEvent registration{1,0xfedcba9876543210ULL};
    CHECK(cordial_shim_epoll_ctl(eq,1,fds[0],&registration)==0);
    CHECK(cordial_shim_epoll_ctl(eq,1,fds[0],&registration)==-1 && errno==EEXIST);
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==0);
    CHECK(write(fds[1],"ab",2)==2);
    int n=cordial_shim_epoll_wait(eq,events,2,0);
    std::fprintf(output,"READY count=%d events=%x data=%llx\n",n,events[0].events,static_cast<unsigned long long>(events[0].data));
    CHECK(n==1 && events[0].events==1 && events[0].data==registration.data);
    char byte;CHECK(read(fds[0],&byte,1)==1 && byte=='a');
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==1);
    CHECK(read(fds[0],&byte,1)==1 && byte=='b');
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==0);
    std::fprintf(output,"PASS native epoll create/registration/level/partial drain/packed token\n");
    registration.events=1|0x80000000u;registration.data=0x123456789abcdef0ULL;
    CHECK(cordial_shim_epoll_ctl(eq,3,fds[0],&registration)==0);
    CHECK(write(fds[1],"cd",2)==2);
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==1 && events[0].data==registration.data);
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==0);
    CHECK(read(fds[0],&byte,1)==1 && read(fds[0],&byte,1)==1);
    CHECK(write(fds[1],"e",1)==1 && cordial_shim_epoll_wait(eq,events,2,0)==1);
    CHECK(read(fds[0],&byte,1)==1);
    registration.events=1|0x40000000u;
    CHECK(cordial_shim_epoll_ctl(eq,3,fds[0],&registration)==0);
    CHECK(write(fds[1],"f",1)==1 && cordial_shim_epoll_wait(eq,events,2,0)==1);
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==0);
    CHECK(cordial_shim_epoll_ctl(eq,3,fds[0],&registration)==0);
    CHECK(cordial_shim_epoll_wait(eq,events,2,0)==1 && read(fds[0],&byte,1)==1);
    registration.events=1;
    CHECK(cordial_shim_epoll_ctl(eq,3,fds[0],&registration)==0);
    std::fprintf(output,"PASS native epoll edge transitions/oneshot/rearm\n");
    pthread_t thread;
#ifdef CORDIAL_ORBIS
    CHECK(scePthreadCreate(&thread,nullptr,writer,reinterpret_cast<void*>(static_cast<intptr_t>(fds[1])),"epoll-writer")==0);
#else
    CHECK(pthread_create(&thread,nullptr,writer,reinterpret_cast<void*>(static_cast<intptr_t>(fds[1])))==0);
#endif
    auto start=micros();CHECK(cordial_shim_epoll_wait(eq,events,2,1000)==1);
    auto elapsed=micros()-start;CHECK(elapsed>=20000 && elapsed<1000000);
    void* result=reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
    CHECK(scePthreadJoin(thread,&result)==0 && !result);
#else
    CHECK(pthread_join(thread,&result)==0 && !result);
#endif
    CHECK(read(fds[0],&byte,1)==1 && byte=='x');
    start=micros();CHECK(cordial_shim_epoll_wait(eq,events,2,30)==0);elapsed=micros()-start;
    CHECK(elapsed>=20000 && elapsed<500000);
    CHECK(cordial_shim_epoll_wait(eq,events,0,0)==-1 && errno==EINVAL);
    CHECK(cordial_shim_epoll_ctl(eq,2,fds[0],nullptr)==0);
    CHECK(cordial_shim_epoll_ctl(eq,2,fds[0],nullptr)==-1 && errno==ENOENT);
    CHECK(epoll_shim_close(fds[0])==0 && epoll_shim_close(fds[1])==0 && epoll_shim_close(eq)==0);
    CHECK(output_events.before==123 && output_events.after==456);
    pthread_t workers[4];
    for(auto& worker:workers) {
#ifdef CORDIAL_ORBIS
        CHECK(scePthreadCreate(&worker,nullptr,cycle,nullptr,"epoll-cycle")==0);
#else
        CHECK(pthread_create(&worker,nullptr,cycle,nullptr)==0);
#endif
    }
    for(auto& worker:workers) {
#ifdef CORDIAL_ORBIS
        CHECK(scePthreadJoin(worker,&result)==0 && !result);
#else
        CHECK(pthread_join(worker,&result)==0 && !result);
#endif
    }
    std::fprintf(output,"PASS native epoll four workers/64 independent create-register-wait-close cycles\n");
    std::fprintf(output,"PASS isolated native epoll levels/edges/oneshot/token/wake/timeout/close; no Android provider yet\n");
}
