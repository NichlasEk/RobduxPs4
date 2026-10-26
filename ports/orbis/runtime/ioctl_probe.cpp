#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <unistd.h>
extern "C" int cordial_native_network_ready();
#ifndef CORDIAL_ORBIS
static int (*real_ioctl)(int,int,...);
static int broken_ioctl(int fd,int request,...){
    if(request==0x5450||request==0x5451||static_cast<unsigned>(request)==0xdeadbeef)return real_ioctl(fd,request);
    va_list args;va_start(args,request);void* p=va_arg(args,void*);va_end(args);
    if(p&&request==0x5421&&std::getenv("CORDIAL_IOCTL_NEGATIVE_BIO"))return 0;
    if(p&&request==0x541b&&std::getenv("CORDIAL_IOCTL_NEGATIVE_READ")){int zero=0;std::memcpy(p,&zero,4);return 0;}
    return real_ioctl(fd,request,p);
}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-ioctl-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    int pipefd[2];if(::pipe(pipefd)){std::fprintf(output,"FAIL pipe errno=%d\n",errno);return 1;}
    int queued=-1;
#ifdef CORDIAL_ORBIS
    unsigned long read_request=0x4004667fUL;
#else
    unsigned long read_request=FIONREAD;
#endif
    if(::ioctl(pipefd[0],read_request,&queued)||queued!=0){std::fprintf(output,"FAIL native pipe ioctl errno=%d count=%d\n",errno,queued);return 1;}
    if(!cordial_native_network_ready())return 1;
    int listener=::socket(AF_INET,SOCK_STREAM,0),peer=-1,stream=-1;
    sockaddr_in address{};address.sin_family=AF_INET;
#ifdef CORDIAL_ORBIS
    address.sin_len=sizeof(address);
#endif
    const unsigned char ip[]={127,0,0,1};std::memcpy(&address.sin_addr,ip,4);
    socklen_t length=sizeof(address);
    if(listener<0||::bind(listener,reinterpret_cast<sockaddr*>(&address),length)||::getsockname(listener,reinterpret_cast<sockaddr*>(&address),&length)||::listen(listener,1)){
        std::fprintf(output,"FAIL TCP listener errno=%d\n",errno);return 1;}
    peer=::socket(AF_INET,SOCK_STREAM,0);
    if(peer<0||::connect(peer,reinterpret_cast<sockaddr*>(&address),length)||(stream=::accept(listener,nullptr,nullptr))<0){std::fprintf(output,"FAIL TCP pair errno=%d\n",errno);return 1;}
    ::close(listener);
    linker::init();auto symbols=cordial::libc_symbols();
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_IOCTL_NEGATIVE_BIO")||std::getenv("CORDIAL_IOCTL_NEGATIVE_READ")){
        real_ioctl=reinterpret_cast<int(*)(int,int,...)>(symbols.at("ioctl"));symbols["ioctl"]=reinterpret_cast<void*>(&broken_ioctl);
    }
#endif
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_ioctl_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL ioctl load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)(int,int,int,int)>(linker::dlsym(guest,"cordial_ioctl_test"));
    errno=1234;int result=test?test(pipefd[0],pipefd[1],stream,peer):-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android ioctl result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    ::close(pipefd[0]);::close(pipefd[1]);::close(stream);::close(peer);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android ioctl descriptor flags/pipe bytes/stream bytes/bounds/unsupported UDP\n");
    if(output!=stdout)std::fclose(output);return 0;
}
