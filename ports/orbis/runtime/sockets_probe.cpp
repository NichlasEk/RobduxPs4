#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <sys/socket.h>
#include <netinet/in.h>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#ifndef CORDIAL_ORBIS
#include <sys/wait.h>
#include <sys/resource.h>
#include <signal.h>
#include <unistd.h>
static ssize_t fake_send(int,const void*,size_t n,size_t,int,const void*,uint32_t){return n;}
static int (*real_accept4)(int,void*,uint32_t*,int);
static int ignored_accept_flags(int fd,void* address,uint32_t* size,int flags){return real_accept4(fd,address,size,flags&~(0x800|0x80000));}
static void* no_control(const void*,const void*){return nullptr;}
static int (*real_name)(int,void*,uint32_t*);
static int unbounded_name(int fd,void* output,uint32_t* length){
    if(!output||!length)return real_name(fd,output,length);
    unsigned char address[128]{};uint32_t full=sizeof(address);
    int rc=real_name(fd,address,&full);if(rc<0)return rc;
    std::memcpy(output,address,full);*length=full;return 0;
}
#endif
static int native_address(int fd,int family,const void* guest,uint32_t length,int peer){
    int saved=errno;unsigned char bytes[128]{};socklen_t n=sizeof(bytes);auto* a=reinterpret_cast<sockaddr*>(bytes);
    int rc=peer?::getpeername(fd,a,&n) : ::getsockname(fd,a,&n);errno=saved;
    int af=family==2?AF_INET:AF_INET6;
    return rc||n!=length||a->sa_family!=af||std::memcmp(bytes+2,static_cast<const unsigned char*>(guest)+2,length-2);
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-sockets-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    errno=0;ssize_t invalid_send=::sendto(-1,"x",1,0,nullptr,0);
    if(invalid_send!=-1||errno!=EBADF){std::fprintf(output,"FAIL native sendto signed return=%lld errno=%d\n",static_cast<long long>(invalid_send),errno);return 1;}
    linker::init();auto symbols=cordial::libc_symbols();
#ifndef CORDIAL_ORBIS
    real_accept4=reinterpret_cast<int(*)(int,void*,uint32_t*,int)>(symbols.at("accept4"));
    if(std::getenv("CORDIAL_ACCEPT4_IGNORE_FLAGS"))symbols["accept4"]=reinterpret_cast<void*>(&ignored_accept_flags);
    if(std::getenv("CORDIAL_CHECKED_SEND_NOOP"))symbols["__sendto_chk"]=reinterpret_cast<void*>(&fake_send);
    if(std::getenv("CORDIAL_SOCKET_NO_CONTROL"))symbols["__cmsg_nxthdr"]=reinterpret_cast<void*>(&no_control);
    if(std::getenv("CORDIAL_SOCKET_NEGATIVE_FULL_COPY")){
        real_name=reinterpret_cast<int(*)(int,void*,uint32_t*)>(symbols.at("getsockname"));
        symbols["getsockname"]=reinterpret_cast<void*>(&unbounded_name);
    }
#endif
    symbols.emplace("cordial_probe_socket_address",reinterpret_cast<void*>(&native_address));
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_sockets_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL sockets load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_sockets_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android sockets result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    auto* errors=static_cast<int*>(linker::dlsym(guest,"cordial_socket_error_readback"));
    std::fprintf(output,"ICMP SO_ERROR IPv4=%d IPv6=%d\n",errors?errors[0]:-1,errors?errors[1]:-1);
    if(result||!isolated||!errors||errors[0]!=111||errors[1]!=111)return 1;
#ifndef CORDIAL_ORBIS
    auto fatal=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_sendto_fatal"));
    pid_t child=fork();
    if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);if(fatal)fatal();_exit(101);}
    int status=0;
    if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGABRT)return 1;
    std::fprintf(output,"PASS Android checked send bounds terminate with SIGABRT\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android IPv4/IPv6 UDP/TCP/accept bounds/WAITALL/half-close/flags/ICMP errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
