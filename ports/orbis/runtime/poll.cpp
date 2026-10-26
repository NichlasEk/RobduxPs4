#include "providers.h"
#include "error.h"
#include <poll.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <new>
#include <cerrno>
extern "C" int* cordial_guest_errno();
namespace {
struct GuestPoll {int32_t fd;int16_t events,revents;};
static_assert(sizeof(GuestPoll)==8&&offsetof(GuestPoll,revents)==6,"Android pollfd ABI");
struct Error {int saved=errno;~Error(){errno=saved;}};
int fail(int e){*cordial_guest_errno()=e;return -1;}
int guest_poll(void* array,uint32_t count,int timeout){
    Error error;
    if(count>65536)return fail(22);
    if(count&&!array)return fail(14);
    try {
        std::vector<pollfd> native(count);
        std::vector<uint16_t> wanted(count);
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
        errno=0;int rc=::poll(native.data(),static_cast<nfds_t>(count),timeout);
        if(rc<0)return fail(cordial::guest_error(errno?errno:EIO,false));
        if(static_cast<uint32_t>(rc)>count)return fail(5);
        int ready=0;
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
            result&=wanted[i]|0x38; // ERR/HUP/NVAL are returned without a request.
            out.revents=out.fd<0?0:result;
            if(out.revents)++ready;
        }
        for(uint32_t i=0;i<count;++i)std::memcpy(bytes+i*8+6,&native[i].revents,2);
        return ready;
    }catch(const std::bad_alloc&){return fail(12);}
}
}
namespace cordial {
Symbols poll_symbols(){return {{"poll",reinterpret_cast<void*>(&guest_poll)}};}
}
