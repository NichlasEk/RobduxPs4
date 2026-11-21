#include "wake_pipe.h"
#include "event_counter.h"
#include "error.h"
#include "message_errors.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#ifdef CORDIAL_ORBIS
#include <orbis/Net.h>
extern "C" int* eventfd_net_error() __asm__("sceNetErrnoLoc");
#endif
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <mutex>
#include <memory>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <cerrno>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_native_network_ready();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}};
int fail(int e){*cordial_guest_errno()=e;return -1;}
int native_error(){return cordial::guest_error(errno?errno:EIO,false);}
constexpr uint64_t maximum=UINT64_MAX-1;
struct Waiter {
    int input=-1,output=-1;
    ~Waiter(){if(input>=0)::close(input);if(output>=0)::close(output);}
};
struct Counter {
    std::mutex mutex;
    int fd=-1,peer=-1,status=2;
    uint64_t value=0;
    bool semaphore=false,readable=false,full=false,broken=false;
    std::vector<Waiter*> waiters;
    ~Counter(){if(fd>=0)::close(fd);if(peer>=0)::close(peer);}
};
std::mutex registry_mutex;
std::unordered_map<int,std::shared_ptr<Counter>> registry;
std::shared_ptr<Counter> lookup(int fd){std::lock_guard<std::mutex> lock(registry_mutex);auto it=registry.find(fd);return it==registry.end()?nullptr:it->second;}
int set_cloexec(int fd,int flags){
#ifdef CORDIAL_ORBIS
    // Apply the actual BSD descriptor flag on the backing socket.
    return ::ioctl(fd,(flags&FD_CLOEXEC)?0x20006601UL:0x20006602UL,nullptr);
#else
    return ::fcntl(fd,F_SETFD,flags);
#endif
}
int set_backing_nonblocking(int fd){
#ifdef CORDIAL_ORBIS
    // F_SETFL and FIONBIO are rejected for these sockets in a PS4 title.
    // SO_NBIO passed the physical wake, drain and rearm probe.
    int enabled=1;
    int result=sceNetSetsockopt(fd,0xffff,0x1200,&enabled,sizeof(enabled));
    if(result>=0)return 0;
    const int error=*eventfd_net_error();
    if(error!=ENOPROTOOPT){errno=error;return -1;}
    // shadPS4 implements AF_UNIX socketpair outside its sceNet socket option
    // handler. Fall back only when the native option is unavailable.
    int current=::fcntl(fd,F_GETFL);
    result=current<0?-1 : ::fcntl(fd,F_SETFL,current|O_NONBLOCK);
    NET_NOTE("eventfd_nonblock_fallback",result,result<0?errno:0);
    return result;
#else
    return ::fcntl(fd,F_SETFL,O_NONBLOCK);
#endif
}
int setup(int fd,bool cloexec){
    int rc=set_backing_nonblocking(fd);
    if(rc<0){NET_NOTE("eventfd_nonblock_error",rc,errno);return rc;}
    rc=set_cloexec(fd,cloexec?FD_CLOEXEC:0);
    if(rc<0){NET_NOTE("eventfd_setfd_error",rc,errno);}
    return rc;
}
bool sync(Counter& state,uint64_t desired){
    // Read readiness is one persistent byte; write readiness is real socket
    // backpressure only at the counter maximum. Guest I/O never sees these bytes.
    if(state.fd<0){state.full=desired==maximum;state.readable=desired!=0;return true;}
    char buffer[4096]{};
    if((desired==maximum)!=state.full){
        for(;;){
            ssize_t n=desired==maximum?::write(state.fd,buffer,sizeof(buffer)) : ::read(state.peer,buffer,sizeof(buffer));
            if(n>0)continue;if(n<0&&errno==EINTR)continue;
            if(n<0&&errno==EAGAIN)break;state.broken=true;return false;
        }
        state.full=desired==maximum;
    }
    if((desired!=0)!=state.readable){
        char byte=1;ssize_t n;
        do{n=desired?::write(state.peer,&byte,1) : ::read(state.fd,&byte,1);}while(n<0&&errno==EINTR);
        if(n!=1){state.broken=true;return false;}state.readable=desired!=0;
    }
    return true;
}
void notify(Counter& state){for(auto* waiter:state.waiters){char byte=1;ssize_t n;do{n=::write(waiter->output,&byte,1);}while(n<0&&errno==EINTR);}}
int wait(Counter& state,std::unique_lock<std::mutex>& lock){
    Waiter waiter;int pair[2];if(cordial::create_wake_pipe(pair))return fail(native_error());waiter.input=pair[0];waiter.output=pair[1];
    try{state.waiters.push_back(&waiter);}catch(const std::bad_alloc&){return fail(12);}
    lock.unlock();pollfd ready{waiter.input,1,0};int rc=::poll(&ready,1,-1);int error=rc<0?native_error():0;lock.lock();
    state.waiters.erase(std::find(state.waiters.begin(),state.waiters.end(),&waiter));
    if(rc<0)return fail(error);return 0;
}
int create_impl(unsigned initial,int flags){
    Error guard;if(flags&~(1|0x800|0x80000))return fail(22);
    try{
        auto state=std::make_shared<Counter>();state->semaphore=flags&1;state->status=2|(flags&0x800);
        if(!cordial_native_network_ready())return fail(5);
        int pair[2];
        if(::socketpair(AF_UNIX,SOCK_STREAM,0,pair)){
            NET_NOTE("eventfd_socketpair_error",-1,errno);
            return fail(native_error());
        }
        state->fd=pair[0];state->peer=pair[1];
        if(setup(state->fd,flags&0x80000)||setup(state->peer,true))return fail(native_error());
        if(!sync(*state,initial))return fail(5);state->value=initial;
        std::lock_guard<std::mutex> lock(registry_mutex);if(!registry.emplace(state->fd,state).second)return fail(5);
        cordial::net::forget_message_error(state->fd);return state->fd;
    }catch(const std::bad_alloc&){return fail(12);}
}
int create(unsigned initial,int flags){
    int rc=create_impl(initial,flags);
    if(rc<0){NET_NOTE("guest_eventfd_error",flags,*cordial_guest_errno());}
    else{NET_NOTE("guest_eventfd_ready",flags,0);}
    return rc;
}
}
namespace cordial::events {
bool owns(int fd){Error guard;return bool(lookup(fd));}
bool ioctl(int fd,unsigned command,void* pointer,int& result){
    Error guard;auto state=lookup(fd);if(!state)return false;std::lock_guard<std::mutex> lock(state->mutex);
    if(state->fd<0){result=fail(9);return true;}
    if(command==0x5421){
        if(!pointer){result=fail(14);return true;}
        int value;std::memcpy(&value,pointer,sizeof(value));
        state->status=(state->status&~0x800)|(value?0x800:0);
        notify(*state);result=0;return true;
    }
    if(command==0x5450||command==0x5451){
        result=set_cloexec(fd,command==0x5451?FD_CLOEXEC:0);
        if(result<0)fail(native_error());return true;
    }
    result=fail(25);return true;
}
Symbols symbols(){return {{"eventfd",reinterpret_cast<void*>(&create)}};}
bool read(int fd,void* output,size_t size,ssize_t& result){
    Error guard;auto state=lookup(fd);if(!state)return false;
    if(size<8){result=fail(22);return true;}
    std::unique_lock<std::mutex> lock(state->mutex);
    for(;;){
        if(state->broken){result=fail(5);return true;}
        if(state->value)break;if(state->status&0x800){result=fail(11);return true;}
        if(wait(*state,lock)){result=-1;return true;}
    }
    uint64_t value=state->semaphore?1:state->value;uint64_t next=state->value-value;
    if(!sync(*state,next)){result=fail(5);return true;}
    state->value=next;notify(*state);
    // Linux consumes the counter before a failing copy to the output pointer.
    if(!output){result=fail(14);return true;}
    std::memcpy(output,&value,8);result=8;return true;
}
bool write(int fd,const void* input,size_t size,ssize_t& result){
    Error guard;auto state=lookup(fd);if(!state)return false;
    if(size!=8){result=fail(22);return true;}if(!input){result=fail(14);return true;}
    uint64_t value;std::memcpy(&value,input,8);if(value==UINT64_MAX){result=fail(22);return true;}
    std::unique_lock<std::mutex> lock(state->mutex);
    for(;;){
        if(state->broken){result=fail(5);return true;}
        if(value<=maximum-state->value)break;if(state->status&0x800){result=fail(11);return true;}
        if(wait(*state,lock)){result=-1;return true;}
    }
    if(!sync(*state,state->value+value)){result=fail(5);return true;}
    state->value+=value;notify(*state);result=8;return true;
}
bool close_native(int fd,int& result){
    std::shared_ptr<Counter> state;
    {std::lock_guard<std::mutex> lock(registry_mutex);auto it=registry.find(fd);if(it==registry.end())return false;state=it->second;registry.erase(it);}
    int error;
    {std::lock_guard<std::mutex> lock(state->mutex);state->fd=-1;result=::close(fd);error=errno;cordial::net::forget_message_error(fd);}
    state.reset();errno=error;return true;
}
bool close(int fd,int& result){
    Error guard;if(!close_native(fd,result))return false;
    if(result<0)fail(native_error());return true;
}
bool fcntl(int fd,int command,int argument,int& result){
    Error guard;auto state=lookup(fd);if(!state)return false;std::lock_guard<std::mutex> lock(state->mutex);
    if(state->fd<0){result=fail(9);return true;}
    if(command==3){result=state->status;return true;}
    if(command==4){
        // Preserve the tested Linux eventfd status flags; backing sockets stay nonblocking.
        if(argument&0x4000){result=fail(22);return true;}
        if(argument&~(3|0x800|0x400|0x2000|0x8000)){result=fail(95);return true;}
        state->status=2|(argument&(0x800|0x400));notify(*state);result=0;return true;
    }
    if(command==1||command==2){
        result=command==1?::fcntl(fd,F_GETFD):set_cloexec(fd,argument);
        if(result<0)fail(native_error());
        return true;
    }
    result=fail(95);return true;
}
}
