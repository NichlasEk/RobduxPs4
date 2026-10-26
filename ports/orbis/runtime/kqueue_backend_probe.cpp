#include <cstdio>
#include <cstdint>
#include <cstddef>
#include <cerrno>
#include <unistd.h>
#include <ctime>
#include <fcntl.h>
#include <poll.h>
#include <orbis/libkernel.h>

// PS4/FreeBSD event ABI; SDK omits sys/event.h but exports both functions.
struct NativeEvent {
    uintptr_t ident;
    int16_t filter;
    uint16_t flags;
    uint32_t fflags;
    intptr_t data;
    void* udata;
};
static_assert(sizeof(NativeEvent)==32 && offsetof(NativeEvent,udata)==24);
extern "C" int native_kqueue() __asm__("kqueue");
extern "C" int native_kevent(int,const NativeEvent*,int,NativeEvent*,int,const timespec*) __asm__("kevent");
static FILE* output;
static void* delayed_write(void* value) {
    sceKernelUsleep(50000);
    return write(static_cast<int>(reinterpret_cast<intptr_t>(value)),"d",1)==1?nullptr:reinterpret_cast<void*>(1);
}
#define CHECK(x) do { if(!(x)) { std::fprintf(output,"FAIL kqueue backend line %d errno=%d\n",__LINE__,errno);return 1; } } while(0)
int main() {
    output=std::fopen("/data/cordial-kqueue-backend.log","w");
    if(!output)return 1;
    std::setvbuf(output,nullptr,_IONBF,0);
    int queue=native_kqueue();CHECK(queue>=0);
    CHECK(fcntl(queue,F_GETFD)==0 && fcntl(queue,F_SETFD,FD_CLOEXEC)==0 && fcntl(queue,F_GETFD)==FD_CLOEXEC);
    int pipefd[2];CHECK(pipe(pipefd)==0);
    timespec zero{};
    NativeEvent change{static_cast<uintptr_t>(pipefd[0]),-1,1,0,0,reinterpret_cast<void*>(0x123456789abcdef0ULL)};
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    std::fprintf(output,"REGISTERED read filter fd=%d queue=%d\n",pipefd[0],queue);
    NativeEvent ready[2]{};
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    CHECK(write(pipefd[1],"ab",2)==2);
    int count=native_kevent(queue,nullptr,0,ready,2,&zero);
    std::fprintf(output,"READINESS result=%d ident=%lu filter=%d flags=%u data=%ld\n",count,
                 static_cast<unsigned long>(ready[0].ident),ready[0].filter,ready[0].flags,static_cast<long>(ready[0].data));
    CHECK(count==1 && ready[0].ident==change.ident && ready[0].filter==-1 && ready[0].udata==change.udata && ready[0].data==2 && ready[0].flags==0);
    char byte;
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='a');
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && ready[0].data==1);
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='b');
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    std::fprintf(output,"PASS kqueue read level/partial drain/data/opaque token\n");
    // Mode flags belong to registration: replace the level filter first.
    change.flags=2;CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    change.flags=1|0x20; // EV_ADD | EV_CLEAR: future epoll edge backend.
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(write(pipefd[1],"ab",2)==2);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    CHECK(read(pipefd[0],&byte,1)==1 && read(pipefd[0],&byte,1)==1);
    CHECK(write(pipefd[1],"c",1)==1);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1);
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='c');
    change.flags=2; // EV_DELETE
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    change.ident=pipefd[1];change.filter=-2;change.flags=1|0x10;
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && ready[0].filter==-2 && ready[0].ident==change.ident);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    change.ident=pipefd[0];change.filter=-1;change.flags=1;
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    OrbisPthread writer;
    CHECK(scePthreadCreate(&writer,nullptr,delayed_write,reinterpret_cast<void*>(static_cast<intptr_t>(pipefd[1])),"kqueue-writer")==0);
    timespec second{1,0};auto start=sceKernelGetProcessTime();
    CHECK(native_kevent(queue,nullptr,0,ready,2,&second)==1 && ready[0].data==1);
    auto elapsed=sceKernelGetProcessTime()-start;
    CHECK(elapsed>=20000 && elapsed<1000000);
    void* worker_result=reinterpret_cast<void*>(1);CHECK(scePthreadJoin(writer,&worker_result)==0 && !worker_result);
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='d');
    change.flags=8;CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(write(pipefd[1],"e",1)==1 && native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    change.flags=4;CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && read(pipefd[0],&byte,1)==1 && byte=='e');
    change.flags=2|0x40;CHECK(native_kevent(queue,&change,1,ready,2,&zero)==1 && ready[0].flags==0x4000 && ready[0].data==0);
    CHECK(native_kevent(queue,&change,1,ready,2,&zero)==1 && ready[0].flags==0x4000 && ready[0].data==2);
    change.flags=1;CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(write(pipefd[1],"f",1)==1 && close(pipefd[0])==0 && close(pipefd[1])==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    CHECK(pipe(pipefd)==0 && write(pipefd[1],"g",1)==1);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    CHECK(close(pipefd[0])==0 && close(pipefd[1])==0);
    change={99,-11,1|0x20,0,0,reinterpret_cast<void*>(0x87654321)};
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    change.flags=0;change.fflags=0x1000000;
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && ready[0].ident==99 && ready[0].filter==-11 && ready[0].udata==change.udata);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    // Timer identifiers are arbitrary values, not descriptors.
    change={0xfedcba9876543210ULL,-7,1|0x10,0,50,reinterpret_cast<void*>(0x123456789abcdef0ULL)};
    start=sceKernelGetProcessTime();
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    pollfd timer_poll{queue,POLLIN,0};CHECK(poll(&timer_poll,1,1000)==1 && (timer_poll.revents&POLLIN));
    CHECK(native_kevent(queue,nullptr,0,ready,2,&second)==1);
    elapsed=sceKernelGetProcessTime()-start;
    CHECK(elapsed>=30000 && elapsed<1000000);
    CHECK(ready[0].ident==change.ident && ready[0].filter==-7 && ready[0].data==1 && ready[0].udata==change.udata);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    change.flags=1;change.data=10;
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    sceKernelUsleep(75000);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && ready[0].data>=5);
    change.flags=2;CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    change.flags=1|0x10;change.data=25;
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&second)==1 && ready[0].data==1);
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    std::fprintf(output,"PASS native kqueue timer milliseconds/oneshot/periodic counts/delete/rearm/opaque token\n");
    CHECK(close(queue)==0);
    std::fprintf(output,"PASS native kqueue blocking wake/disable/enable/receipts/close-reuse/user event/fcntl\n");
    std::fprintf(output,"PASS native kqueue read/write/level/edge/oneshot/close; no Android epoll yet\n");
    return 0;
}
