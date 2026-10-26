#include "providers.h"
#include "epoll_ownership.h"
#include <fcntl.h>
#include "event_counter.h"
#include "terminals.h"
#include "error.h"
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <cerrno>
extern "C" int* cordial_guest_errno();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}
    int finish(int rc){if(rc<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return rc;}};
int fail(int e){*cordial_guest_errno()=e;return -1;}
int guest_ioctl(int fd,int request,...){
    Error error;unsigned long native;
    const uint32_t command=static_cast<uint32_t>(request);
    if(cordial_timer_owned(fd)){
        if(command==0x5450||command==0x5451)return error.finish(::fcntl(fd,F_SETFD,command==0x5451?FD_CLOEXEC:0));
        if(command!=0x5421)return fail(25);
        va_list args;va_start(args,request);const int* pointer=va_arg(args,const int*);va_end(args);
        if(!pointer)return fail(14);
        int flags;if(!cordial_epoll_status(fd,3,0,&flags))return fail(9);
        if(flags<0)return -1;
        flags=*pointer?(flags|0x800):(flags&~0x800);
        int result;if(!cordial_epoll_status(fd,4,flags,&result))return fail(9);
        return result;
    }
    if(cordial::events::owns(fd)){
        // Only FIONBIO consumes an argument for a counter. Never expose the
        // socket's FIONREAD byte count or change its native nonblocking mode.
        void* pointer=nullptr;
        if(command==0x5421){va_list args;va_start(args,request);pointer=va_arg(args,void*);va_end(args);}
        int result;if(cordial::events::ioctl(fd,command,pointer,result))return result;
        return fail(9);
    }
    if(command>=0x5401&&command<=0x5404){
        va_list args;va_start(args,request);void* pointer=va_arg(args,void*);va_end(args);
        return cordial::terminal_ioctl(fd,command,pointer);
    }
    // Android requests are 32-bit Linux values, not native BSD _IOC words.
    switch(command){
#ifdef CORDIAL_ORBIS
        case 0x541b:native=0x4004667fUL;break;
        case 0x5421:native=0x8004667eUL;break;
        case 0x5451:native=0x20006601UL;break;
        case 0x5450:native=0x20006602UL;break;
#else
        case 0x541b:native=FIONREAD;break;
        case 0x5421:native=FIONBIO;break;
        case 0x5451:native=FIOCLEX;break;
        case 0x5450:native=FIONCLEX;break;
#endif
        default:return fail(25); // Do not fetch a vararg for unknown/no-argument requests.
    }
    if(command==0x5450||command==0x5451){errno=0;return error.finish(::ioctl(fd,native,nullptr));}
    va_list args;va_start(args,request);void* pointer=va_arg(args,void*);va_end(args);
    if(!pointer)return fail(14);
    int value=0;static_assert(sizeof(value)==4,"ioctl pointed integer ABI");
    if(command==0x5421)std::memcpy(&value,pointer,4);
    else {
        int type=0;socklen_t size=sizeof(type);errno=0;
        int rc=::getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&size);
        if(rc<0&&errno!=ENOTSOCK)return error.finish(rc);
        // BSD reports total queued UDP bytes; Linux reports the next datagram.
        // Peeking can consume a pending socket error. Until the native PEEKLEN
        // contract is established, reject datagram queries on both backends.
        if(rc==0&&(size!=sizeof(type)||type!=SOCK_STREAM))return fail(95);
    }
    errno=0;int rc=error.finish(::ioctl(fd,native,&value));
    if(rc==0&&command==0x541b)std::memcpy(pointer,&value,4);
    return rc;
}
}
namespace cordial {
Symbols ioctl_symbols(){return {{"ioctl",reinterpret_cast<void*>(&guest_ioctl)}};}
}
