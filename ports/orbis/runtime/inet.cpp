#include "inet.h"
#include "error.h"
#include <arpa/inet.h>
#include <cstring>
#include <net/if.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdint>
extern "C" int cordial_native_network_ready();
extern "C" int* cordial_guest_errno();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}};
unsigned interface_index(const char* name){
    Error guard;
    if(!name){*cordial_guest_errno()=14;return 0;}
    if(!*name||strnlen(name,16)>=16){*cordial_guest_errno()=19;return 0;}
    unsigned result=0;int failure=0;
#ifdef CORDIAL_ORBIS
    // PS4 payload SDK / FreeBSD SIOCGIFINDEX: name[16], short index at 16,
    // 32-byte ifreq. Never pass the SDK's Linux ioctl number/ifreq layout.
    struct alignas(8) Request {char name[16];uint16_t index;unsigned char rest[14];};
    static_assert(sizeof(Request)==32,"Orbis interface request ABI");
    if(!cordial_native_network_ready()){*cordial_guest_errno()=5;return 0;}
    int fd=::socket(AF_INET,SOCK_DGRAM,0);
    if(fd<0){*cordial_guest_errno()=cordial::guest_error(errno,false);return 0;}
    Request request{};std::memcpy(request.name,name,std::strlen(name)+1);
    if(::fcntl(fd,F_SETFD,FD_CLOEXEC)<0)failure=errno;
    else if(::ioctl(fd,0xc0206920UL,&request)<0)failure=errno;
    else result=request.index;
    ::close(fd);
#else
    errno=0;result=::if_nametoindex(name);if(!result)failure=errno;
#endif
    if(!result)*cordial_guest_errno()=(failure==ENODEV||failure==ENXIO)?19:cordial::guest_error(failure?failure:EIO,false);
    return result;
}
int family(int af){return af==2?AF_INET:af==10?AF_INET6:-1;}
int parse(int af,const char* text,void* out){
    Error guard;int native=family(af);
    if(native<0){*cordial_guest_errno()=97;return -1;}
    unsigned char bytes[16];errno=0;
    int result=::inet_pton(native,text,bytes);
    if(result==1)std::memcpy(out,bytes,af==2?4:16);
    else if(result<0)*cordial_guest_errno()=cordial::guest_error(errno,false);
    return result;
}
const char* format(int af,const void* bytes,char* out,unsigned int size){
    Error guard;int native=family(af);
    if(native<0){*cordial_guest_errno()=97;return nullptr;}
    // Format locally so short buffers retain their original contents.
    char text[INET6_ADDRSTRLEN];errno=0;
    if(!::inet_ntop(native,bytes,text,sizeof(text))){*cordial_guest_errno()=cordial::guest_error(errno,false);return nullptr;}
    size_t needed=std::strlen(text)+1;
    if(size<needed){*cordial_guest_errno()=28;return nullptr;}
    std::memcpy(out,text,needed);return out;
}
}
namespace cordial {Symbols inet_symbols(){return {{"if_nametoindex",reinterpret_cast<void*>(&interface_index)},{"inet_pton",reinterpret_cast<void*>(&parse)},{"inet_ntop",reinterpret_cast<void*>(&format)}};}}
