#include "providers.h"
#include "error.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <climits>
#include <cstddef>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_native_network_ready();
namespace {
static_assert(sizeof(socklen_t)==4&&sizeof(sockaddr_in)==16&&sizeof(sockaddr_in6)==28,"socket lengths");
static_assert(offsetof(sockaddr_in,sin_port)==2&&offsetof(sockaddr_in,sin_addr)==4,"IPv4 offsets");
static_assert(offsetof(sockaddr_in6,sin6_port)==2&&offsetof(sockaddr_in6,sin6_flowinfo)==4&&offsetof(sockaddr_in6,sin6_addr)==8&&offsetof(sockaddr_in6,sin6_scope_id)==24,"IPv6 offsets");
struct Error {int saved=errno;Error(){errno=0;}~Error(){errno=saved;}
    template<class T>T finish(T r){if(r<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return r;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
union Address {sockaddr base;sockaddr_in v4;sockaddr_in6 v6;unsigned char bytes[128];};
int family(int guest){return guest==2?AF_INET:guest==10?AF_INET6:-1;}
int input(const void* source,uint32_t length,Address& out,socklen_t& size){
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
int output(const Address& source,socklen_t size,void* destination,uint32_t* capacity){
    uint16_t af=source.base.sa_family==AF_INET?2:source.base.sa_family==AF_INET6?10:0;
    if(!af)return 97;uint32_t needed=af==2?16:28;if(size<needed||size>sizeof(Address))return 5;
    unsigned char guest[28]{};std::memcpy(guest,&af,2);std::memcpy(guest+2,source.bytes+2,needed-2);
    uint32_t count=*capacity<needed?*capacity:needed;if(count)std::memcpy(destination,guest,count);
    *capacity=needed;return 0;
}
int socket_open(int domain,int type,int protocol){
    Error error;int af=family(domain);if(af<0)return fail(97);
    constexpr int flags=0x80000|0x800;
    if(type&~(flags|0xf))return fail(22);int base=type&0xf;
    if(base!=1&&base!=2)return fail(93);
    if(!cordial_native_network_ready())return fail(5);
    int fd=error.finish(::socket(af,base,protocol));if(fd<0)return fd;
    int rc=0;
    if(type&0x80000)rc=::fcntl(fd,F_SETFD,FD_CLOEXEC);
    if(rc==0&&(type&0x800)){int current=::fcntl(fd,F_GETFL,0);rc=current<0? -1 : ::fcntl(fd,F_SETFL,current|O_NONBLOCK);}
    if(rc<0){error.finish(rc);::close(fd);return -1;}return fd;
}
int bind_address(int fd,const void* p,uint32_t length){
    Error error;Address address{};socklen_t size;int e=input(p,length,address,size);if(e)return fail(e);
    return error.finish(::bind(fd,&address.base,size));
}
int connect_address(int fd,const void* p,uint32_t length){
    Error error;Address address{};socklen_t size;int e=input(p,length,address,size);if(e)return fail(e);
    return error.finish(::connect(fd,&address.base,size));
}
int name(int fd,void* p,uint32_t* length,bool peer){
    Error error;if(!length||(!p&&*length))return fail(14);Address address{};socklen_t size=sizeof(address);
    int rc=error.finish(peer?::getpeername(fd,&address.base,&size) : ::getsockname(fd,&address.base,&size));
    if(rc<0)return rc;int e=output(address,size,p,length);return e?fail(e):0;
}
int local_name(int fd,void* p,uint32_t* length){return name(fd,p,length,false);}
int peer_name(int fd,void* p,uint32_t* length){return name(fd,p,length,true);}
int option(int level,int guest,int& native_level,int& native,bool writing){
    if(level==6&&guest==1){native_level=IPPROTO_TCP;native=TCP_NODELAY;return 0;}
    if(level!=1)return 92;native_level=SOL_SOCKET;
    switch(guest){
        case 2:native=SO_REUSEADDR;break;
        case 3:if(writing)return 92;native=SO_TYPE;break;
        case 4:if(writing)return 92;native=SO_ERROR;break;
        case 6:native=SO_BROADCAST;break;
        case 7:native=SO_SNDBUF;break;
        case 8:native=SO_RCVBUF;break;
        case 9:native=SO_KEEPALIVE;break;
        default:return 92;
    }return 0;
}
int get_option(int fd,int level,int key,void* value,uint32_t* length){
    Error error;int native_level,native,e=option(level,key,native_level,native,false);if(e)return fail(e);
    if(!length||(!value&&*length))return fail(14);
    int data=0;socklen_t size=sizeof(data);
    int rc=error.finish(::getsockopt(fd,native_level,native,&data,&size));if(rc<0)return rc;
    if(size!=sizeof(data))return fail(5);
    if(level==1&&key==4&&data)data=cordial::guest_error(data,false);
    uint32_t copied=*length<4?*length:4;if(copied)std::memcpy(value,&data,copied);*length=copied;return 0;
}
int set_option(int fd,int level,int key,const void* value,uint32_t length){
    Error error;int native_level,native,e=option(level,key,native_level,native,true);if(e)return fail(e);
    if(!value)return fail(14);if(length<4)return fail(22);int data;std::memcpy(&data,value,4);
    return error.finish(::setsockopt(fd,native_level,native,&data,sizeof(data)));
}
int message_flags(int flags,int& native){
    // SDK sys/socket.h retains Linux MSG values; raw Orbis uses BSD values.
    if(flags&~(0x2|0x40|0x100|0x4000))return 95;
#ifdef CORDIAL_ORBIS
    native=(flags&2)|((flags&0x40)?0x80:0)|((flags&0x100)?0x40:0)|((flags&0x4000)?0x20000:0);
#else
    native=flags;
#endif
    return 0;
}
ssize_t send_packet(int fd,const void* data,size_t size,int flags,const void* to,uint32_t length){
    Error error;int native,e=message_flags(flags,native);if(e)return fail(e);
    if(size>INT_MAX)return fail(90); // Current emulator/backend length domain is signed int.
    Address address{};socklen_t n=0;
    if(to){e=input(to,length,address,n);if(e)return fail(e);}
    return error.finish(::sendto(fd,data,size,native,to?&address.base:nullptr,n));
}
ssize_t receive_packet(int fd,void* data,size_t size,int flags,void* from,uint32_t* length){
    Error error;int native,e=message_flags(flags,native);if(e)return fail(e);
    if(size>INT_MAX)return fail(90);if(from&&!length)return fail(14);
    Address address{};socklen_t n=sizeof(address);
    ssize_t rc=error.finish(::recvfrom(fd,data,size,native,from?&address.base:nullptr,from?&n:nullptr));
    if(rc<0)return rc;if(from){e=output(address,n,from,length);if(e)return fail(e);}return rc;
}
}
namespace cordial {
Symbols socket_symbols(){return {{"socket",reinterpret_cast<void*>(&socket_open)},
    {"getsockopt",reinterpret_cast<void*>(&get_option)},{"setsockopt",reinterpret_cast<void*>(&set_option)},
    {"bind",reinterpret_cast<void*>(&bind_address)},{"connect",reinterpret_cast<void*>(&connect_address)},
    {"getsockname",reinterpret_cast<void*>(&local_name)},{"getpeername",reinterpret_cast<void*>(&peer_name)},
    {"sendto",reinterpret_cast<void*>(&send_packet)},{"recvfrom",reinterpret_cast<void*>(&receive_packet)}};}
}
