#include "providers.h"
#include "message_errors.h"
#include "message_abi.h"
#include <unistd.h>
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstddef>
#ifndef CORDIAL_ORBIS
extern "C" ssize_t __real_write(int,const void*,size_t);
extern "C" ssize_t __wrap_write(int fd,const void* data,size_t size){
    if(size==1&&std::getenv("CORDIAL_MESSAGE_DROP_WAKE"))return 1;
    return __real_write(fd,data,size);
}
#endif
static long (*real_send)(int,const void*,int);
static long fake_send(int fd,const void* message,int flags){return fd<0||!static_cast<const cordial::net::GuestMessage*>(message)->vector_count?real_send(fd,message,flags):11;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-messages-probe.log","w");
#else
    FILE* out=stdout;
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    symbols["cordial_probe_message_waiters"]=reinterpret_cast<void*>(&cordial::net::message_waiters);
    real_send=reinterpret_cast<long(*)(int,const void*,int)>(symbols.at("sendmsg"));
    if(std::getenv("CORDIAL_MESSAGE_FAKE_SEND"))symbols["sendmsg"]=reinterpret_cast<void*>(&fake_send);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_messages_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL messages load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_messages_test"));
    errno=1234;int result=run?run():-1;if(errno!=1234)result=-2;
    if(result)std::fprintf(out,"FAIL messages line=%d\n",result);
    else std::fprintf(out,"PASS Android message vectors/IPv4/IPv6/peek/truncation/timestamps/bounds/errors\n");
    return result?1:0;
}
