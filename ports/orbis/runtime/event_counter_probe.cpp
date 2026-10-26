#include <mcpelauncher/linker.h>
#include "providers.h"
#include "event_counter.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstdarg>
#include <fcntl.h>
extern "C" int cordial_native_network_ready();
namespace {
ssize_t (*real_read)(int,void*,size_t);
ssize_t (*real_write)(int,const void*,size_t);
int (*real_close)(int);
int (*real_fcntl)(int,int,...);
int (*real_event)(unsigned,int);
ssize_t read_event(int fd,void* p,size_t n){ssize_t result;if(cordial::events::read(fd,p,n,result))return result;return real_read(fd,p,n);}
ssize_t write_event(int fd,const void* p,size_t n){ssize_t result;if(cordial::events::write(fd,p,n,result))return result;return real_write(fd,p,n);}
int close_event(int fd){int result;if(cordial::events::close(fd,result))return result;return real_close(fd);}
int fcntl_event(int fd,int command,...){int value=0;if(command!=1&&command!=3){va_list a;va_start(a,command);value=va_arg(a,int);va_end(a);}int result;if(cordial::events::fcntl(fd,command,value,result))return result;return real_fcntl(fd,command,value);}
int wrong_semaphore(unsigned initial,int flags){return real_event(initial,flags&~1);}
}
static int descriptor_count(){int saved=errno,count=0;for(int fd=0;fd<1024;++fd)if(::fcntl(fd,F_GETFD)>=0)++count;errno=saved;return count;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-event-counter-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);linker::init();auto symbols=cordial::libc_symbols();
    real_read=reinterpret_cast<decltype(real_read)>(symbols.at("read"));real_write=reinterpret_cast<decltype(real_write)>(symbols.at("write"));
    real_close=reinterpret_cast<decltype(real_close)>(symbols.at("close"));real_fcntl=reinterpret_cast<decltype(real_fcntl)>(symbols.at("fcntl"));
    auto events=cordial::events::symbols();real_event=reinterpret_cast<decltype(real_event)>(events.at("eventfd"));
    if(std::getenv("CORDIAL_EVENT_IGNORE_SEMAPHORE"))events["eventfd"]=reinterpret_cast<void*>(&wrong_semaphore);
    for(const auto& item:events)symbols[item.first]=item.second;
    symbols["read"]=reinterpret_cast<void*>(&read_event);symbols["write"]=reinterpret_cast<void*>(&write_event);symbols["close"]=reinterpret_cast<void*>(&close_event);symbols["fcntl"]=reinterpret_cast<void*>(&fcntl_event);
    linker::load_library("libc.so",symbols);void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_event_counter_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL event counter load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_event_counter_test"));auto* cases=static_cast<int*>(linker::dlsym(guest,"cordial_event_counter_cases"));
    if(!cordial_native_network_ready())return 2;int before=descriptor_count();
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android event counter result=%d native_errno_preserved=%d cases=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,cases?*cases:-1);
    int after=descriptor_count();std::fprintf(output,"EVENT_COUNTER descriptor readback 0..1023 before=%d after=%d\n",before,after);
    if(result||!isolated||!cases||*cases!=8||before!=after)return 1;
    if(linker::dlclose(guest))return 1;std::fprintf(output,"PASS Android event counter aggregation/semaphore/flags/blocking/poll/select\n");if(output!=stdout)std::fclose(output);return 0;
}
