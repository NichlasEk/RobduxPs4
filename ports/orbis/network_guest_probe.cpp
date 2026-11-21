/* Exercise the actual Android provider, not only its native socket backend. */
#include "runtime/providers.h"
#include <cstdint>
#include <cstring>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_network_guest_poll(int fd,int* revents,int* error){
 struct Poll{int32_t fd;int16_t events,revents;};
 static_assert(sizeof(Poll)==8,"Android poll ABI");
 auto symbols=cordial::poll_symbols();
 auto poll=reinterpret_cast<int(*)(void*,uint32_t,int)>(symbols.at("poll"));
 Poll p{fd,4,0};*cordial_guest_errno()=0;int rc=poll(&p,1,1000);
 *revents=p.revents;*error=rc<0?*cordial_guest_errno():0;return rc;
}
