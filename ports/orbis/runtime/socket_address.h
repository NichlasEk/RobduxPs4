#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <cstdint>
#include <cstring>
#include <cstddef>
namespace cordial::net {
static_assert(sizeof(socklen_t)==4&&sizeof(sockaddr_in)==16&&sizeof(sockaddr_in6)==28,"socket lengths");
static_assert(offsetof(sockaddr_in,sin_port)==2&&offsetof(sockaddr_in,sin_addr)==4,"IPv4 offsets");
static_assert(offsetof(sockaddr_in6,sin6_port)==2&&offsetof(sockaddr_in6,sin6_flowinfo)==4&&offsetof(sockaddr_in6,sin6_addr)==8&&offsetof(sockaddr_in6,sin6_scope_id)==24,"IPv6 offsets");
union Address {sockaddr base;sockaddr_in v4;sockaddr_in6 v6;unsigned char bytes[128];};
inline int family(int guest){return guest==2?AF_INET:guest==10?AF_INET6:-1;}
inline int input(const void* source,uint32_t length,Address& out,socklen_t& size){
    if(!source)return 14;if(length<2||length>sizeof(Address))return 22;
    uint16_t af;std::memcpy(&af,source,2);int native=family(af);if(native<0)return 97;
    size=af==2?16:28;if(length<size)return 22;
    std::memset(&out,0,sizeof(out));std::memcpy(out.bytes+2,static_cast<const unsigned char*>(source)+2,size-2);
    out.base.sa_family=native;
#ifdef CORDIAL_ORBIS
    out.base.sa_len=size;
#endif
    return 0;
}
inline int output(const Address& source,socklen_t size,void* destination,uint32_t* capacity){
    if(source.base.sa_family==AF_UNIX){
        // Only unnamed local-pair addresses are exposed. Pathname/abstract UNIX
        // addresses need separate length and namespace translation.
        if(size!=2)return 95;
        const uint16_t local=1;uint32_t count=*capacity<2?*capacity:2;
        if(count)std::memcpy(destination,&local,count);*capacity=2;return 0;
    }
    uint16_t af=source.base.sa_family==AF_INET?2:source.base.sa_family==AF_INET6?10:0;
    if(!af)return 97;uint32_t needed=af==2?16:28;if(size<needed||size>sizeof(Address))return 5;
    unsigned char guest[28]{};std::memcpy(guest,&af,2);std::memcpy(guest+2,source.bytes+2,needed-2);
    uint32_t count=*capacity<needed?*capacity:needed;if(count)std::memcpy(destination,guest,count);
    *capacity=needed;return 0;
}
}
