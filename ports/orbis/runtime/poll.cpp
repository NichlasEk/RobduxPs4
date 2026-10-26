#include "providers.h"
#include "message_errors.h"
#include "error.h"
#include <poll.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <new>
#include <cerrno>
#include <ctime>
#include <unistd.h>
#include <algorithm>
#include <fcntl.h>
#include <cstdlib>
extern "C" int* cordial_guest_errno();
namespace {
void check_set(int fd,size_t capacity){if(fd<0||fd>=1024||capacity<128)std::abort();}
int checked_bit(int fd,const void* set,size_t capacity){
    check_set(fd,capacity);uint64_t word;
    std::memcpy(&word,static_cast<const unsigned char*>(set)+(fd/64)*8,8);
    return (word>>(fd%64))&1;
}
void change_bit(int fd,void* set,size_t capacity,bool enabled){
    check_set(fd,capacity);auto* address=static_cast<unsigned char*>(set)+(fd/64)*8;
    uint64_t word;std::memcpy(&word,address,8);const uint64_t mask=uint64_t(1)<<(fd%64);
    word=enabled?word|mask:word&~mask;std::memcpy(address,&word,8);
}
void set_bit(int fd,void* set,size_t capacity){change_bit(fd,set,capacity,true);}
void clear_bit(int fd,void* set,size_t capacity){change_bit(fd,set,capacity,false);}
struct GuestPoll {int32_t fd;int16_t events,revents;};
static_assert(sizeof(GuestPoll)==8&&offsetof(GuestPoll,revents)==6,"Android pollfd ABI");
struct Error {int saved=errno;~Error(){errno=saved;}};
struct Wake {cordial::net::MessageWake value;~Wake(){cordial::net::unregister_message_wake(value);}};
int64_t now_millis(){timespec value{};
#ifdef CORDIAL_ORBIS
    constexpr int clock=4;
#else
    constexpr int clock=CLOCK_MONOTONIC;
#endif
    if(::clock_gettime(clock,&value))return -1;return value.tv_sec*1000+value.tv_nsec/1000000;
}
int fail(int e){*cordial_guest_errno()=e;return -1;}
int guest_poll(void* array,uint32_t count,int timeout){
    Error error;
    if(count>65535)return fail(22);
    if(count&&!array)return fail(14);
    try {
        std::vector<pollfd> native(count+1);
        std::vector<uint16_t> wanted(count);
        std::vector<bool> invalid(count);bool any_invalid=false;
        auto* bytes=static_cast<unsigned char*>(array);
        for(uint32_t i=0;i<count;++i){
            GuestPoll guest;std::memcpy(&guest,bytes+i*8,8);
            auto& out=native[i];out.fd=guest.fd;out.revents=0;
            if(guest.fd<0){out.events=0;continue;}
            const uint16_t flags=guest.events;wanted[i]=flags;
            // RDHUP is not BSD's same-numbered POLLINIGNEOF. Reject it until
            // an EOF-aware native implementation can preserve queued data.
            if(flags&~0x3ffu)return fail(95);
#ifdef CORDIAL_ORBIS
            // SDK macros retain Linux values; libkernel poll uses BSD words.
            out.events=(flags&0xff)|((flags&0x100)?4:0)|((flags&0x200)?0x100:0);
#else
            out.events=flags;
#endif
        }
        // Snapshot invalid descriptors before allocating the wake pipe: otherwise
        // its endpoints can reuse a closed guest number and hide POLLNVAL.
        for(uint32_t i=0;i<count;++i)if(native[i].fd>=0&&::fcntl(native[i].fd,F_GETFD)<0&&errno==EBADF){invalid[i]=true;any_invalid=true;native[i].fd=-1;}
        Wake wake;if(cordial::net::register_message_wake(wake.value,native.data(),count))return fail(cordial::guest_error(errno?errno:EIO,false));
        native[count]={wake.value.read_fd,1,0};
        int64_t deadline=0;if(timeout>0){int64_t now=now_millis();if(now<0)return fail(cordial::guest_error(errno?errno:EIO,false));deadline=now+timeout;}
        int ready=0;
        for(;;){
        int wait=timeout;
        if(timeout>0){int64_t now=now_millis();if(now<0)return fail(cordial::guest_error(errno?errno:EIO,false));wait=static_cast<int>(std::max<int64_t>(0,deadline-now));}
        for(uint32_t i=0;i<count;++i)if(cordial::net::has_message_error(native[i].fd)){wait=0;break;}
        if(any_invalid)wait=0;
        errno=0;int rc=::poll(native.data(),static_cast<nfds_t>(count+1),wait);
        if(rc<0)return fail(cordial::guest_error(errno?errno:EIO,false));
        if(static_cast<uint32_t>(rc)>count+1)return fail(5);
        ready=0;
        for(uint32_t i=0;i<count;++i){
            auto& out=native[i];uint16_t bits=out.revents,result;
#ifdef CORDIAL_ORBIS
            if(bits&~0x1ffu)return fail(95);
            result=bits&0xfb; // Preserve basic/read-band events; translate write aliases.
            if(bits&4)result|=wanted[i]&(4|0x100);
            if(bits&0x100)result|=0x200;
#else
            if(bits&~0x3ffu)return fail(95);
            result=bits;
#endif
            if(cordial::net::has_message_error(out.fd))result|=8;
            result&=wanted[i]|0x38; // ERR/HUP/NVAL are returned without a request.
            out.revents=invalid[i]?0x20:(out.fd<0?0:result);
            if(out.revents)++ready;
        }
        if(ready||!rc||timeout==0)break;
        if(native[count].revents){unsigned char bytes[64];while(::read(wake.value.read_fd,bytes,sizeof(bytes))>0){}}
        if(timeout>0){int64_t now=now_millis();if(now<0)return fail(cordial::guest_error(errno?errno:EIO,false));if(now>=deadline)break;}
        }
        for(uint32_t i=0;i<count;++i)std::memcpy(bytes+i*8+6,&native[i].revents,2);
        return ready;
    }catch(const std::bad_alloc&){return fail(12);}
}
}
namespace cordial {
Symbols poll_symbols(){return {{"__FD_SET_chk",reinterpret_cast<void*>(&set_bit)},{"__FD_CLR_chk",reinterpret_cast<void*>(&clear_bit)},{"__FD_ISSET_chk",reinterpret_cast<void*>(&checked_bit)},{"poll",reinterpret_cast<void*>(&guest_poll)}};}
}
