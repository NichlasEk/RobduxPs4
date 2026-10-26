#include <mcpelauncher/linker.h>
#include "providers.h"
#include "socketpairs.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <cstdarg>
#include <sys/socket.h>
extern "C" int* cordial_guest_errno();
#ifndef CORDIAL_ORBIS
static bool inject_flag_failure;
static int flag_calls,flag_descriptors[2];
extern "C" int __real_fcntl(int,int,...);
extern "C" int __wrap_fcntl(int fd,int command,...){
    if(command==F_GETFD||command==F_GETFL)return __real_fcntl(fd,command);
    va_list args;va_start(args,command);
    if(command==F_SETFD||command==F_SETFL||command==F_DUPFD||command==F_DUPFD_CLOEXEC){
        int value=va_arg(args,int);va_end(args);
        if(inject_flag_failure&&command==F_SETFD){
            flag_descriptors[flag_calls++]=fd;
            if(flag_calls==2){errno=EIO;return -1;}
        }
        return __real_fcntl(fd,command,value);
    }
    void* value=va_arg(args,void*);va_end(args);return __real_fcntl(fd,command,value);
}
#endif
namespace {
int (*real_pair)(int,int,int,void*);
int broken_pair(int family,int type,int protocol,void* out){
    int result=real_pair(family,type,protocol,out);if(result)return result;
    if(std::getenv("CORDIAL_PAIR_IGNORE_FLAGS"))for(int fd:{static_cast<int*>(out)[0],static_cast<int*>(out)[1]}){
        ::fcntl(fd,F_SETFD,0);int flags=::fcntl(fd,F_GETFL);::fcntl(fd,F_SETFL,flags&~O_NONBLOCK);
    }
    return result;
}
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-socketpairs-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);
#ifdef CORDIAL_ORBIS
    for(int mode=0;mode<2;++mode){
        int raw[2]={-123,-456};errno=77;
        int invalid=::socketpair(AF_UNIX,mode?0:SOCK_STREAM,mode?0:999,raw);
        std::fprintf(output,"NATIVE_PAIR invalid_mode=%d result=%d errno=%d output=%d/%d\n",mode,invalid,errno,raw[0],raw[1]);
        if(invalid!=-1||errno!=(mode?ESOCKTNOSUPPORT:EPROTONOSUPPORT)||raw[0]!=-123||raw[1]!=-456){std::fprintf(output,"FAIL native pair error propagation\n");return 1;}
    }
#endif
    linker::init();auto symbols=cordial::libc_symbols();auto pairs=cordial::socketpair_symbols();
    real_pair=reinterpret_cast<int(*)(int,int,int,void*)>(pairs.at("socketpair"));
#ifndef CORDIAL_ORBIS
    int untouched[2]={-123,-456};errno=1234;inject_flag_failure=true;
    int injected=real_pair(1,1|0x800|0x80000,0,untouched);inject_flag_failure=false;
    bool clean=injected==-1&&*cordial_guest_errno()==5&&errno==1234&&untouched[0]==-123&&untouched[1]==-456&&flag_calls==2;
    for(int fd:flag_descriptors)clean=clean&&::fcntl(fd,F_GETFD)==-1&&errno==EBADF;
    if(!clean){std::fprintf(output,"FAIL socketpair partial flag cleanup\n");return 1;}
    std::fprintf(output,"PASS socketpair partial flag failure closes both endpoints; output unchanged\n");
    if(std::getenv("CORDIAL_PAIR_IGNORE_FLAGS"))pairs["socketpair"]=reinterpret_cast<void*>(&broken_pair);
#endif
    for(const auto& entry:pairs)symbols[entry.first]=entry.second;linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_socketpairs_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL socketpairs load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_socketpairs_test"));
    auto* cases=static_cast<int*>(linker::dlsym(guest,"cordial_socketpairs_cases"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android socketpairs result=%d native_errno_preserved=%d cases=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,cases?*cases:-1);
    if(result||!isolated||!cases||*cases!=8||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android socketpairs stream/datagram/seqpacket/flags/half-close/messages/errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
