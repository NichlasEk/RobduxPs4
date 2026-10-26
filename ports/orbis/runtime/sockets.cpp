#include "event_counter.h"
#include "providers.h"
#include "error.h"
#include "socket_address.h"
#include "message_abi.h"
#include "message_errors.h"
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
#include <cstdlib>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_native_network_ready();
namespace {
struct Error {int saved=errno;Error(){errno=0;}~Error(){errno=saved;}
    template<class T>T finish(T r){if(r<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return r;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
using namespace cordial::net;
void* next_control(const GuestMessage* message,const void* current){
    // Use Android layout and 8-byte alignment, never native BSD CMSG macros.
    // A next header need only fit; its own length is examined on the next call.
    if(!message||!current||!message->control)return nullptr;
    uintptr_t base=reinterpret_cast<uintptr_t>(message->control);
    uintptr_t position=reinterpret_cast<uintptr_t>(current);
    size_t size=message->control_size;
    if(size>UINTPTR_MAX-base||position<base||position-base>size)return nullptr;
    size_t remaining=size-(position-base);
    if(remaining<16)return nullptr;
    size_t length;std::memcpy(&length,current,sizeof(length));
    if(length>SIZE_MAX-7)return nullptr;
    size_t advance=(length+7)&~size_t(7);
    if(advance>remaining-16)return nullptr;
    return reinterpret_cast<void*>(position+advance);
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
    if(rc<0){error.finish(rc);::close(fd);return -1;}forget_message_error(fd);return fd;
}
int bind_address(int fd,const void* p,uint32_t length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;Address address{};socklen_t size;int e=input(p,length,address,size);if(e)return fail(e);
    return error.finish(::bind(fd,&address.base,size));
}
int connect_address(int fd,const void* p,uint32_t length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;Address address{};socklen_t size;int e=input(p,length,address,size);if(e)return fail(e);
    return error.finish(::connect(fd,&address.base,size));
}
int name(int fd,void* p,uint32_t* length,bool peer){
    if(cordial::events::owns(fd))return fail(88);
    Error error;if(!length||(!p&&*length))return fail(14);Address address{};socklen_t size=sizeof(address);
    int rc=error.finish(peer?::getpeername(fd,&address.base,&size) : ::getsockname(fd,&address.base,&size));
    if(rc<0)return rc;int e=output(address,size,p,length);return e?fail(e):0;
}
int listen_socket(int fd,int backlog){
    if(cordial::events::owns(fd))return fail(88);Error error;return error.finish(::listen(fd,backlog));}
int shutdown_socket(int fd,int how){
    if(cordial::events::owns(fd))return fail(88);
    Error error;if(how<0||how>2)return fail(22);
    return error.finish(::shutdown(fd,how));
}
int accept_flags(int fd,void* address,uint32_t* length,int requested){
    if(cordial::events::owns(fd))return fail(88);
    Error error;if(requested&~(0x800|0x80000))return fail(22);if(address&&!length)return fail(14);
    Address native{};socklen_t size=sizeof(native);
    int accepted=error.finish(::accept(fd,address?&native.base:nullptr,address?&size:nullptr));
    if(accepted<0)return accepted;
    // Linux accept does not inherit O_NONBLOCK or FD_CLOEXEC from the listener.
    int flags=::fcntl(accepted,F_GETFL,0);
    if(flags<0||::fcntl(accepted,F_SETFL,(flags&~O_NONBLOCK)|((requested&0x800)?O_NONBLOCK:0))<0||::fcntl(accepted,F_SETFD,(requested&0x80000)?FD_CLOEXEC:0)<0){
        error.finish(-1);::close(accepted);return -1;
    }
    if(address){int e=output(native,size,address,length);if(e){::close(accepted);return fail(e);}}
    forget_message_error(accepted);return accepted;
}
int accept_socket(int fd,void* address,uint32_t* length){return accept_flags(fd,address,length,0);}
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
        case 29:
#ifdef CORDIAL_ORBIS
            native=0x400; // BSD SO_TIMESTAMP, not the SDK Linux leftover.
#else
            native=SO_TIMESTAMP;
#endif
            break;
        default:return 92;
    }return 0;
}
int get_option(int fd,int level,int key,void* value,uint32_t* length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;int native_level,native,e=option(level,key,native_level,native,false);if(e)return fail(e);
    if(!length||(!value&&*length))return fail(14);
    int pending=level==1&&key==4?take_message_error(fd):0;
    if(pending){uint32_t copied=*length<4?*length:4;if(copied)std::memcpy(value,&pending,copied);*length=copied;return 0;}
    int data=0;socklen_t size=sizeof(data);
    int rc=error.finish(::getsockopt(fd,native_level,native,&data,&size));if(rc<0)return rc;
    if(size!=sizeof(data))return fail(5);
    if(level==1&&key==4&&data)data=cordial::guest_error(data,false);
    uint32_t copied=*length<4?*length:4;if(copied)std::memcpy(value,&data,copied);*length=copied;return 0;
}
int set_option(int fd,int level,int key,const void* value,uint32_t length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;int native_level,native,e=option(level,key,native_level,native,true);if(e)return fail(e);
    if(!value)return fail(14);if(length<4)return fail(22);int data;std::memcpy(&data,value,4);
    return error.finish(::setsockopt(fd,native_level,native,&data,sizeof(data)));
}
int message_flags(int flags,int& native){
    // SDK sys/socket.h retains Linux MSG values; raw Orbis uses BSD values.
    if(flags&~(0x1|0x2|0x40|0x100|0x4000))return 95;
#ifdef CORDIAL_ORBIS
    native=(flags&3)|((flags&0x40)?0x80:0)|((flags&0x100)?0x40:0)|((flags&0x4000)?0x20000:0);
#else
    native=flags;
#endif
    return 0;
}
ssize_t send_packet(int fd,const void* data,size_t size,int flags,const void* to,uint32_t length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;int native,e=message_flags(flags,native);if(e)return fail(e);
    if(size>INT_MAX)return fail(90); // Current emulator/backend length domain is signed int.
    Address address{};socklen_t n=0;
    if(to){e=input(to,length,address,n);if(e)return fail(e);}
    return error.finish(::sendto(fd,data,size,native,to?&address.base:nullptr,n));
}
ssize_t checked_send_packet(int fd,const void* data,size_t size,size_t available,int flags,const void* to,uint32_t length){
    if(size>available)std::abort();
    return send_packet(fd,data,size,flags,to,length);
}
ssize_t receive_packet(int fd,void* data,size_t size,int flags,void* from,uint32_t* length){
    if(cordial::events::owns(fd))return fail(88);
    Error error;int native,e=message_flags(flags,native);if(e)return fail(e);
    if(size>INT_MAX)return fail(90);if(from&&!length)return fail(14);
    if(int pending=take_message_error(fd))return fail(pending);
    Address address{};socklen_t n=sizeof(address);
    ssize_t rc=error.finish(::recvfrom(fd,data,size,native,from?&address.base:nullptr,from?&n:nullptr));
    if(rc<0)return rc;if(from){if(!n){*length=0;return rc;}e=output(address,n,from,length);if(e)return fail(e);}return rc;
}
}
namespace cordial {
Symbols socket_symbols(){return {{"__cmsg_nxthdr",reinterpret_cast<void*>(&next_control)},
    {"socket",reinterpret_cast<void*>(&socket_open)},
    {"getsockopt",reinterpret_cast<void*>(&get_option)},{"setsockopt",reinterpret_cast<void*>(&set_option)},
    {"accept4",reinterpret_cast<void*>(&accept_flags)},
    {"accept",reinterpret_cast<void*>(&accept_socket)},{"listen",reinterpret_cast<void*>(&listen_socket)},
    {"shutdown",reinterpret_cast<void*>(&shutdown_socket)},
    {"bind",reinterpret_cast<void*>(&bind_address)},{"connect",reinterpret_cast<void*>(&connect_address)},
    {"getsockname",reinterpret_cast<void*>(&local_name)},{"getpeername",reinterpret_cast<void*>(&peer_name)},
    {"__sendto_chk",reinterpret_cast<void*>(&checked_send_packet)},
    {"sendto",reinterpret_cast<void*>(&send_packet)},{"recvfrom",reinterpret_cast<void*>(&receive_packet)}};}
}
