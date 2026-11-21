/* Exercise the actual Android provider, not only its native socket backend. */
#include "runtime/providers.h"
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
