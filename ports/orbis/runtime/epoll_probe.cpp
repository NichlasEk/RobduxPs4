#include <mcpelauncher/linker.h>
#include "providers.h"
#include "epoll_android.h"
#include "../epoll/api.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <ctime>
extern "C" int cordial_native_network_ready();
namespace {
int (*original_set)(int,int,const itimerspec*,itimerspec*);
int drop_period(int fd,int flags,const itimerspec* value,itimerspec* old){if(!value)return original_set(fd,flags,value,old);auto copy=*value;copy.it_interval={};return original_set(fd,flags,&copy,old);}
int (*original_wait)(int,CordialEpollEvent*,int,int);
int wrong_data(int eq,CordialEpollEvent* data,int n,int timeout){int result=original_wait(eq,data,n,timeout);if(result>0)data[0].data=0;return result;}
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-epoll-probe.log","w");bool control=false;
    if(FILE* flag=std::fopen("/app0/epoll-bad-data","r")){control=true;std::fclose(flag);}
#else
    FILE* out=stdout;bool control=std::getenv("CORDIAL_EPOLL_BAD_DATA")!=nullptr;
#endif
    if(!out || !cordial_native_network_ready())return 2;std::setvbuf(out,nullptr,_IONBF,0);
    bool timer_control=std::getenv("CORDIAL_TIMER_DROP_INTERVAL")!=nullptr;
#ifdef CORDIAL_ORBIS
    if(FILE* flag=std::fopen("/app0/timer-drop-interval","r")){timer_control=true;std::fclose(flag);}
#endif
    linker::init();auto symbols=cordial::libc_symbols();
    for(auto& entry:cordial::stdio_symbols())symbols[entry.first]=entry.second;
    if(control){original_wait=reinterpret_cast<decltype(original_wait)>(symbols.at("epoll_wait"));symbols["epoll_wait"]=reinterpret_cast<void*>(&wrong_data);}
    if(timer_control){original_set=reinterpret_cast<decltype(original_set)>(symbols.at("timerfd_settime"));symbols["timerfd_settime"]=reinterpret_cast<void*>(&drop_period);}
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_epoll_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL epoll load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_epoll_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(out,"%s Android epoll result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result) {
        auto closed=static_cast<int*>(linker::dlsym(guest,"cordial_epoll_stream_close_result"));
        auto error=static_cast<int*>(linker::dlsym(guest,"cordial_epoll_stream_close_errno"));
        if(closed&&error)std::fprintf(out,"stream close result=%d guest_errno=%d\n",*closed,*error);
    }
    if(result||!isolated)return 1;
    auto timer_test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_timer_test"));
    errno=1234;result=timer_test?timer_test():-1;isolated=errno==1234;
    std::fprintf(out,"%s Android timer result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(out,"PASS Android epoll packed events/flags/errno/edge/oneshot/eventfd/close; shared provider\n");
    if(out!=stdout)std::fclose(out);return 0;
}
