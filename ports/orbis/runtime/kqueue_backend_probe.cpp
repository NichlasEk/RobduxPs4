#include <cstdio>
#include <cstdint>
#include <cstddef>
#include <cerrno>
#include <unistd.h>
#include <ctime>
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
#define CHECK(x) do { if(!(x)) { std::fprintf(output,"FAIL kqueue backend line %d errno=%d\n",__LINE__,errno);return 1; } } while(0)
int main() {
    output=std::fopen("/data/cordial-kqueue-backend.log","w");
    if(!output)return 1;
    std::setvbuf(output,nullptr,_IONBF,0);
    int queue=native_kqueue();CHECK(queue>=0);
    int pipefd[2];CHECK(pipe(pipefd)==0);
    timespec zero{};
    NativeEvent change{static_cast<uintptr_t>(pipefd[0]),-1,1,0,0,reinterpret_cast<void*>(0x12345678)};
    CHECK(native_kevent(queue,&change,1,nullptr,0,nullptr)==0);
    std::fprintf(output,"REGISTERED read filter fd=%d queue=%d\n",pipefd[0],queue);
    NativeEvent ready[2]{};
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    CHECK(write(pipefd[1],"ab",2)==2);
    int count=native_kevent(queue,nullptr,0,ready,2,&zero);
    std::fprintf(output,"READINESS result=%d ident=%lu filter=%d flags=%u data=%ld\n",count,
                 static_cast<unsigned long>(ready[0].ident),ready[0].filter,ready[0].flags,static_cast<long>(ready[0].data));
    CHECK(count==1 && ready[0].ident==change.ident && ready[0].filter==-1 && ready[0].udata==change.udata && ready[0].data==2);
    char byte;
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='a');
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==1 && ready[0].data==1);
    CHECK(read(pipefd[0],&byte,1)==1 && byte=='b');
    CHECK(native_kevent(queue,nullptr,0,ready,2,&zero)==0);
    std::fprintf(output,"PASS kqueue read level/partial drain/data/opaque token\n");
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
    CHECK(close(pipefd[0])==0 && close(pipefd[1])==0 && close(queue)==0);
    std::fprintf(output,"PASS native kqueue read/write/level/edge/oneshot/close; no Android epoll yet\n");
    return 0;
}
