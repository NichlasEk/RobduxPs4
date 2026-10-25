#include <cstdio>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <atomic>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
static FILE* output;
static double milliseconds(){
#ifdef CORDIAL_ORBIS
    return sceKernelGetProcessTime()/1000.0;
#else
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1000000.0;
#endif
}
static void* writer(void* argument){
#ifdef CORDIAL_ORBIS
    sceKernelUsleep(50000);
#else
    usleep(50000);
#endif
    int fd=static_cast<int>(reinterpret_cast<intptr_t>(argument));
    return write(fd,"wake",4)==4?nullptr:reinterpret_cast<void*>(1);
}
#define CHECK(x) do{if(!(x)){std::fprintf(output,"FAIL looper backend line %d errno %d\n",__LINE__,errno);return 1;}}while(0)
int main(){
#ifdef CORDIAL_ORBIS
    output=std::fopen("/data/cordial-looper-backend.log","w");
#else
    output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    int ends[2]={-1,-1};CHECK(pipe(ends)==0&&ends[0]>=0&&ends[1]>=0&&ends[0]!=ends[1]);
    CHECK((fcntl(ends[0],F_GETFL)&O_ACCMODE)==O_RDONLY);
    CHECK((fcntl(ends[1],F_GETFL)&O_ACCMODE)==O_WRONLY);
    CHECK(fcntl(ends[0],F_SETFL,O_NONBLOCK)==0);
    CHECK(fcntl(ends[0],F_GETFL)&O_NONBLOCK);
    CHECK(fcntl(ends[0],F_SETFD,FD_CLOEXEC)==0&&fcntl(ends[0],F_GETFD)==FD_CLOEXEC);
    char buffer[8]{};errno=0;CHECK(read(ends[0],buffer,1)==-1&&errno==EAGAIN);
    pollfd events[3]={{ends[0],POLLIN,99},{ends[1],POLLOUT,99},{-1,POLLIN,99}};
    CHECK(poll(events,3,0)==1&&events[0].revents==0&&events[1].revents==POLLOUT&&events[2].revents==0);
    double start=milliseconds();CHECK(poll(events,1,50)==0&&events[0].revents==0);
    double elapsed=milliseconds()-start;CHECK(elapsed>=30&&elapsed<2000);
    CHECK(write(ends[1],"abc",3)==3);
    CHECK(poll(events,1,0)==1&&events[0].revents==POLLIN);
    CHECK(read(ends[0],buffer,2)==2&&!std::memcmp(buffer,"ab",2));
    CHECK(poll(events,1,0)==1&&events[0].revents==POLLIN);
    CHECK(read(ends[0],buffer,1)==1&&buffer[0]=='c');
    CHECK(poll(events,1,0)==0);
    std::fprintf(output,"PASS pipe bytes/nonblocking/fcntl and poll level readiness/timeout %.1f ms\n",elapsed);
    pthread_t thread;
#ifdef CORDIAL_ORBIS
    CHECK(scePthreadCreate(&thread,nullptr,writer,reinterpret_cast<void*>(static_cast<intptr_t>(ends[1])),"looper-writer")==0);
#else
    CHECK(pthread_create(&thread,nullptr,writer,reinterpret_cast<void*>(static_cast<intptr_t>(ends[1])))==0);
#endif
    start=milliseconds();CHECK(poll(events,1,1000)==1&&events[0].revents==POLLIN);
    elapsed=milliseconds()-start;CHECK(elapsed>=20&&elapsed<1500);
    void* result=reinterpret_cast<void*>(1);
#ifdef CORDIAL_ORBIS
    CHECK(scePthreadJoin(thread,&result)==0&&!result);
#else
    CHECK(pthread_join(thread,&result)==0&&!result);
#endif
    CHECK(read(ends[0],buffer,4)==4&&!std::memcmp(buffer,"wake",4));
    CHECK(close(ends[1])==0);
    CHECK(poll(events,1,1000)==1&&(events[0].revents&POLLHUP));
    CHECK(read(ends[0],buffer,1)==0);
    CHECK(close(ends[0])==0);
    events[0].revents=0;start=milliseconds();CHECK(poll(events,1,1000)==1&&events[0].revents==POLLNVAL);
    CHECK(milliseconds()-start<500);
    // Empty polls really wait; they must not be optimised into immediate success.
    start=milliseconds();CHECK(poll(nullptr,0,40)==0&&milliseconds()-start>=20);
    std::fprintf(output,"PASS native looper pipe/poll bytes/timeouts/thread wake/HUP/EOF/NVAL; no Android looper yet\n");
    if(output!=stdout)std::fclose(output);
    return 0;
}
