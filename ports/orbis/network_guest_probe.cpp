/* Exercise the actual Android provider, not only its native socket backend. */
#include "runtime/providers.h"
#include "runtime/event_counter.h"
#include "runtime/socketpairs.h"
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdint>
#include <cstring>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_network_guest_poll(int fd,int timeout,int* revents,int* error){
 struct Poll{int32_t fd;int16_t events,revents;};
 static_assert(sizeof(Poll)==8,"Android poll ABI");
 auto symbols=cordial::poll_symbols();
 auto poll=reinterpret_cast<int(*)(void*,uint32_t,int)>(symbols.at("poll"));
 Poll p{fd,4,0};*cordial_guest_errno()=0;int rc=poll(&p,1,timeout);
 *revents=p.revents;*error=rc<0?*cordial_guest_errno():0;return rc;
}

extern "C" int cordial_network_guest_connect(const void* ipv4,int port,int* rc,int* error){
 auto symbols=cordial::socket_symbols();
 auto open=reinterpret_cast<int(*)(int,int,int)>(symbols.at("socket"));
 auto connect=reinterpret_cast<int(*)(int,const void*,uint32_t)>(symbols.at("connect"));
 unsigned char address[16]{};address[0]=2;address[2]=port>>8;address[3]=port;
 std::memcpy(address+4,ipv4,4);*cordial_guest_errno()=0;
 int fd=open(2,1|0x800|0x80000,0);
 *rc=fd<0?-1:connect(fd,address,sizeof(address));
 *error=*rc<0?*cordial_guest_errno():0;return fd;
}

extern "C" void cordial_network_guest_wakes(int* pair_error,int* pair_ready,int* event_error,int* event_ready){
    constexpr int flags=0x800|0x80000; // Android O_NONBLOCK and O_CLOEXEC.
    auto pair_symbols=cordial::socketpair_symbols();
    auto pair=reinterpret_cast<int(*)(int,int,int,void*)>(pair_symbols.at("socketpair"));
    int endpoints[2];
    int rc=pair(1,1|flags,0,endpoints);
    *pair_error=rc<0?*cordial_guest_errno():0;
    *pair_ready=0;
    if(rc==0){
        int status=fcntl(endpoints[0],F_GETFL), descriptor=fcntl(endpoints[0],F_GETFD);
        char byte=0;
        if(status>=0 && (status&O_NONBLOCK) && descriptor>=0 && (descriptor&FD_CLOEXEC)){
            bool empty=read(endpoints[0],&byte,1)==-1 && errno==EAGAIN;
            *pair_ready=empty && write(endpoints[1],"x",1)==1
                && read(endpoints[0],&byte,1)==1 && byte=='x';
        }
        close(endpoints[0]);close(endpoints[1]);
    }

    auto event_symbols=cordial::events::symbols();
    auto eventfd=reinterpret_cast<int(*)(unsigned,int)>(event_symbols.at("eventfd"));
    int fd=eventfd(1,flags);
    *event_error=fd<0?*cordial_guest_errno():0;
    *event_ready=0;
    if(fd<0)return;
    struct Poll {int32_t fd;int16_t events,revents;};
    static_assert(sizeof(Poll)==8,"Android poll ABI");
    auto poll_symbols=cordial::poll_symbols();
    auto poll=reinterpret_cast<int(*)(void*,uint32_t,int)>(poll_symbols.at("poll"));
    Poll watch{fd,1,0};
    if(poll(&watch,1,0)==1 && (watch.revents&1)){
        uint64_t value=0;
        ssize_t bytes=0;
        bool consumed=cordial::events::read(fd,&value,sizeof(value),bytes)
            && bytes==sizeof(value) && value==1;
        bool empty=cordial::events::read(fd,&value,sizeof(value),bytes)
            && bytes==-1 && *cordial_guest_errno()==11;
        value=2;
        *event_ready=consumed && empty && poll(&watch,1,0)==0
            && cordial::events::write(fd,&value,sizeof(value),bytes) && bytes==sizeof(value)
            && poll(&watch,1,0)==1 && (watch.revents&1)
            && cordial::events::read(fd,&value,sizeof(value),bytes) && bytes==sizeof(value) && value==2;
    }
    int closed=0;
    cordial::events::close_native(fd,closed);
}
