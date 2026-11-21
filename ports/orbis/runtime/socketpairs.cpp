#include "socketpairs.h"
#include "native_network_trace.h"
#include "message_errors.h"
#include "error.h"
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_native_network_ready();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
int pair_impl(int family,int type,int protocol,void* output){
    Error error;
    if(!output)return fail(14);
    constexpr int flags=0x80000|0x800;
    if(type&~(flags|0xf))return fail(22);
    int base=type&0xf;
    if(base!=1&&base!=2&&base!=3&&base!=5)return fail(94);
    if(family!=1)return fail(family==2||family==10?95:97);
    if(protocol!=0&&protocol!=1)return fail(93);
    // Linux UNIX RAW pairs are datagrams; protocol PF_UNIX is an alias for 0.
    if(base==3)base=2;
    static_assert(AF_UNIX==1&&SOCK_STREAM==1&&SOCK_DGRAM==2&&SOCK_SEQPACKET==5,"local socket scalar ABI");
    if(!cordial_native_network_ready())return fail(5);
    int descriptors[2]={-1,-1};errno=0;
    if(::socketpair(AF_UNIX,base,0,descriptors)<0)return fail(cordial::guest_error(errno?errno:EIO,false));
    for(int fd:descriptors){
        int result=::fcntl(fd,F_SETFD,(type&0x80000)?FD_CLOEXEC:0);
        if(result==0){int current=::fcntl(fd,F_GETFL);result=current<0 ? -1 : ::fcntl(fd,F_SETFL,(current&~O_NONBLOCK)|((type&0x800)?O_NONBLOCK:0));}
        if(result<0){int failure=cordial::guest_error(errno?errno:EIO,false);::close(descriptors[0]);::close(descriptors[1]);return fail(failure);}
    }
    for(int fd:descriptors)cordial::net::forget_message_error(fd);
    std::memcpy(output,descriptors,sizeof(descriptors));return 0;
}
int pair(int family,int type,int protocol,void* output){
    int rc=pair_impl(family,type,protocol,output);
    if(rc<0){NET_NOTE("guest_socketpair_error",type,*cordial_guest_errno());}
    else{NET_NOTE("guest_socketpair_ready",type,0);}
    return rc;
}
}
namespace cordial {Symbols socketpair_symbols(){return {{"socketpair",reinterpret_cast<void*>(&pair)}};}}
