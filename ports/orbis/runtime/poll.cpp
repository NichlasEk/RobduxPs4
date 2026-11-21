#include "native_network_trace.h"
#include "providers.h"
#include "epoll_ownership.h"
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
#include <sys/select.h>
#include <array>
#include <limits>
extern "C" int* cordial_guest_errno();
extern "C" __attribute__((weak)) int cordial_managed_poll(pollfd* fds,nfds_t count,int timeout){return ::poll(fds,count,timeout);}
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
    if(::clock_gettime(clock,&value)){NET_NOTE("poll_clock_error",-1,errno);return -1;}return value.tv_sec*1000+value.tv_nsec/1000000;
}
int fail(int e){*cordial_guest_errno()=e;return -1;}
int guest_poll_impl(void* array,uint32_t count,int timeout){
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
            const uint16_t flags=guest.events;wanted[i]=flags;NET_NOTE("guest_poll_events",flags,0);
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
        errno=0;int rc=cordial_managed_poll(native.data(),static_cast<nfds_t>(count+1),wait);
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
struct GuestTimeval {int64_t seconds,microseconds;};
int64_t now_micros(){timespec value{};
#ifdef CORDIAL_ORBIS
    constexpr int clock=4;
#else
    constexpr int clock=CLOCK_MONOTONIC;
#endif
    if(::clock_gettime(clock,&value))return -1;
    return value.tv_sec*1000000+value.tv_nsec/1000;
}
int guest_select_impl(int count,void* reads,void* writes,void* exceptions,GuestTimeval* timeout){
    Error guard;if(count<0||count>65535)return fail(22);
    GuestTimeval requested{};if(timeout)std::memcpy(&requested,timeout,16);
    if(timeout&&(requested.seconds<0||requested.microseconds<0))return fail(22);
    const int64_t start=now_micros();if(start<0)return fail(cordial::guest_error(errno,false));
    constexpr int64_t limit=std::numeric_limits<int64_t>::max();
    int64_t deadline=limit;
    if(timeout){
        int64_t duration=requested.seconds>(limit-requested.microseconds)/1000000?limit:requested.seconds*1000000+requested.microseconds;
        deadline=duration>limit-start?limit:start+duration;
    }
    bool clock_failed=false;
    auto remaining=[&](){int64_t now=now_micros();if(now<0){clock_failed=true;return int64_t(0);}return std::max<int64_t>(0,deadline-now);};
    auto update_timeout=[&](){if(timeout){int64_t left=remaining();GuestTimeval value{left/1000000,left%1000000};std::memcpy(timeout,&value,16);}};
    try{
        const size_t words=(static_cast<size_t>(count)+63)/64;
        std::array<void*,3> outputs{reads,writes,exceptions};
        std::array<std::vector<uint64_t>,3> input;
        for(int set=0;set<3;++set){input[set].resize(words);if(outputs[set]&&words)std::memcpy(input[set].data(),outputs[set],words*8);}
        auto bit=[](const std::vector<uint64_t>& set,int fd){return (set[fd/64]>>(fd%64))&1;};
        std::vector<pollfd> watched;
        for(int fd=0;fd<count;++fd){
            short events=(bit(input[0],fd)?1:0)|(bit(input[1],fd)?4:0)|(bit(input[2],fd)?2:0);
            if(!events)continue;
            if(::fcntl(fd,F_GETFD)<0){int e=cordial::guest_error(errno,false);update_timeout();return fail(e);}
            watched.push_back({fd,events,0});
        }
        const bool managed=std::any_of(watched.begin(),watched.end(),[](const pollfd& fd){return cordial_timer_owned(fd.fd)||cordial_epoll_owned(fd.fd);});
        Wake wake;if(cordial::net::register_message_wake(wake.value,watched.data(),watched.size()))return fail(cordial::guest_error(errno,false));
        const int native_count=std::max(count,wake.value.read_fd+1);
        if(native_count>65536)return fail(24);
        const size_t native_words=(static_cast<size_t>(native_count)+63)/64;
        for(;;){
            auto current=input;for(auto& set:current)set.resize(native_words);
            // Bits above nfds in its last word are ignored, and cleared on success.
            if(count%64)for(auto& set:current)set[words-1]&=(uint64_t(1)<<(count%64))-1;
            if(wake.value.read_fd>=0)current[0][wake.value.read_fd/64]|=uint64_t(1)<<(wake.value.read_fd%64);
            bool pending=false;
            for(const auto& fd:watched)if((fd.events&5)&&cordial::net::has_message_error(fd.fd)){pending=true;break;}
            int64_t left=timeout?remaining():0;timeval native_time{left/1000000,left%1000000};
            if(clock_failed)return fail(5);
            if(pending)native_time={0,0};
            errno=0;int rc;
            if(managed){
                // kqueue-backed anonymous descriptors need the managed readiness
                // path. Preserve select's per-set count and ERR/HUP semantics.
                auto polled=watched;polled.push_back({wake.value.read_fd,1,0});
                int milliseconds=-1;
                if(timeout||pending){
                    int64_t micros=pending?0:left;
                    milliseconds=micros>int64_t(INT32_MAX)*1000?INT32_MAX:static_cast<int>((micros+999)/1000);
                }
                rc=cordial_managed_poll(polled.data(),polled.size(),milliseconds);
                if(rc>=0){
                    for(auto& set:current)std::fill(set.begin(),set.end(),0);
                    for(const auto& fd:polled){
                        if(fd.fd<0)continue;
                        if(fd.revents&0x20){errno=EBADF;rc=-1;break;}
                        const uint64_t mask=uint64_t(1)<<(fd.fd%64);
                        if(fd.revents&(1|8|16))current[0][fd.fd/64]|=mask;
                        if(fd.revents&(4|8))current[1][fd.fd/64]|=mask;
                        if(fd.revents&2)current[2][fd.fd/64]|=mask;
                    }
                }
            }else rc=::select(native_count,
                native_words?reinterpret_cast<fd_set*>(current[0].data()):nullptr,
                native_words?reinterpret_cast<fd_set*>(current[1].data()):nullptr,
                native_words?reinterpret_cast<fd_set*>(current[2].data()):nullptr,
                (timeout||pending)?&native_time:nullptr);
            if(rc<0){int e=cordial::guest_error(errno?errno:EIO,false);update_timeout();return fail(e);}
            int ready=0;
            for(const auto& fd:watched){
                const bool error=cordial::net::has_message_error(fd.fd);
                for(int set=0;set<3;++set){
                    bool found=bit(input[set],fd.fd)&&(bit(current[set],fd.fd)||(set<2&&error));
                    const uint64_t mask=uint64_t(1)<<(fd.fd%64);
                    if(found){current[set][fd.fd/64]|=mask;++ready;}else current[set][fd.fd/64]&=~mask;
                }
            }
            if(ready||!rc||(timeout&&!remaining())){
                if(wake.value.read_fd>=0)current[0][wake.value.read_fd/64]&=~(uint64_t(1)<<(wake.value.read_fd%64));
                for(int set=0;set<3;++set)if(outputs[set]&&words)std::memcpy(outputs[set],current[set].data(),words*8);
                update_timeout();return clock_failed?fail(5):ready;
            }
            if(wake.value.read_fd>=0){unsigned char bytes[64];while(::read(wake.value.read_fd,bytes,sizeof(bytes))>0){}}
        }
    }catch(const std::bad_alloc&){return fail(12);}
}

}
namespace {
int guest_select(int count,void* reads,void* writes,void* exceptions,GuestTimeval* timeout){
 NET_NOTE("guest_select_enter",0,0);
 int rc=guest_select_impl(count,reads,writes,exceptions,timeout);NET_NOTE("guest_select_result",rc,rc<0?*cordial_guest_errno():0);return rc;
}
}

namespace {
int guest_poll(void* array,uint32_t count,int timeout){
 NET_NOTE("guest_poll_enter",count,0);NET_NOTE("guest_poll_timeout",timeout,0);
 int rc=guest_poll_impl(array,count,timeout);NET_NOTE("guest_poll_result",rc,rc<0?*cordial_guest_errno():0);
 // Early idle checks must not exhaust the evidence for later readiness/errors.
 if(rc>0){NET_NOTE("guest_poll_ready",rc,0);}else if(rc<0){NET_NOTE("guest_poll_error",rc,*cordial_guest_errno());}
 return rc;
}
}

namespace cordial {
Symbols poll_symbols(){return {{"select",reinterpret_cast<void*>(&guest_select)},{"__FD_SET_chk",reinterpret_cast<void*>(&set_bit)},{"__FD_CLR_chk",reinterpret_cast<void*>(&clear_bit)},{"__FD_ISSET_chk",reinterpret_cast<void*>(&checked_bit)},{"poll",reinterpret_cast<void*>(&guest_poll)}};}
}
