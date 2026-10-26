#include <mcpelauncher/linker.h>
#include "providers.h"
#include "android.h"
#include "event_counter.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstdarg>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
extern "C" int cordial_native_network_ready();
namespace {
int (*real_event)(unsigned,int);
int (*real_poll)(int,int*,int*,void**);
int hide_output(int timeout,int* fd,int* events,void** data){int rc=real_poll(timeout,fd,events,data);if(events)*events&=~2;return rc;}
ssize_t raw_checked_read(int fd,void* p,size_t n,size_t available){if(n>available)std::abort();return ::read(fd,p,n);}
int wrong_semaphore(unsigned initial,int flags){return real_event(initial,flags&~1);}
}
static int descriptor_count(){int saved=errno,count=0;for(int fd=0;fd<1024;++fd)if(::fcntl(fd,F_GETFD)>=0)++count;errno=saved;return count;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-event-counter-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);linker::init();auto android=cordial::android_symbols();
    real_poll=reinterpret_cast<decltype(real_poll)>(android.at("ALooper_pollOnce"));
    if(std::getenv("CORDIAL_EVENT_HIDE_LOOPER_OUTPUT"))android["ALooper_pollOnce"]=reinterpret_cast<void*>(&hide_output);
    linker::load_library("libandroid.so",android);auto symbols=cordial::libc_symbols();
    auto stdio=cordial::stdio_symbols();symbols.insert(stdio.begin(),stdio.end());
    real_event=reinterpret_cast<decltype(real_event)>(symbols.at("eventfd"));
    if(std::getenv("CORDIAL_EVENT_IGNORE_SEMAPHORE"))symbols["eventfd"]=reinterpret_cast<void*>(&wrong_semaphore);
    if(std::getenv("CORDIAL_EVENT_RAW_CHECKED_READ"))symbols["__read_chk"]=reinterpret_cast<void*>(&raw_checked_read);
    if(std::getenv("CORDIAL_EVENT_RAW_SOCKET_OPTION"))symbols["getsockopt"]=reinterpret_cast<void*>(&::getsockopt);
    if(std::getenv("CORDIAL_EVENT_RAW_SEEK"))symbols["lseek"]=reinterpret_cast<void*>(&::lseek);
    if(std::getenv("CORDIAL_EVENT_RAW_FDOPEN"))symbols["fdopen"]=reinterpret_cast<void*>(&::fdopen);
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
