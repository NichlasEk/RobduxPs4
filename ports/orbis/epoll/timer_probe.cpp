#include "api.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstdint>
#include <ctime>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#undef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#endif
extern "C" {
int cordial_shim_timerfd_create(int,int);
int cordial_shim_timerfd_settime(int,int,const itimerspec*,itimerspec*);
int cordial_shim_timerfd_gettime(int,itimerspec*);
ssize_t epoll_shim_read(int,void*,size_t);
ssize_t epoll_shim_write(int,const void*,size_t);
int cordial_epoll_native_owned(int);
int real_poll(pollfd*,nfds_t,int);
}
static bool drop_interval=false;
extern "C" int __real_cordial_shim_timerfd_settime(int,int,const itimerspec*,itimerspec*);
extern "C" int __wrap_cordial_shim_timerfd_settime(int fd,int flags,const itimerspec* value,itimerspec* old) {
 if(drop_interval && value){auto copy=*value;copy.it_interval={};return __real_cordial_shim_timerfd_settime(fd,flags,&copy,old);}
 return __real_cordial_shim_timerfd_settime(fd,flags,value,old);
}
static FILE* out;
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL native timer line %d errno=%d\n",__LINE__,errno);return 1;}}while(0)
static void pause_ms(int ms){timespec t{ms/1000,(ms%1000)*1000000L};nanosleep(&t,nullptr);}
static int wait_timer(int queue,int timer,int timeout) {
#ifdef TIMER_EPOLL_TEST
 CordialEpollEvent ready{};int result=cordial_shim_epoll_wait(queue,&ready,1,timeout);
 if(result>0 && (ready.events!=1 || ready.data!=0xfedcba9876543210ULL))return -2;
 return result;
#else
 (void)queue;pollfd fd{timer,POLLIN,0};int result=real_poll(&fd,1,timeout);
 return result>0 && fd.revents!=POLLIN?-2:result;
#endif
}
int main(){
#ifdef CORDIAL_ORBIS
 out=fopen("/data/cordial-timer-native.log","w");
 if(FILE* flag=fopen("/app0/timer-drop-interval","r")){drop_interval=true;fclose(flag);}
#else
 out=stdout;drop_interval=getenv("CORDIAL_TIMER_DROP_INTERVAL")!=nullptr;
#endif
 if(!out)return 2;setvbuf(out,nullptr,_IONBF,0);
 CHECK(cordial_shim_timerfd_create(CLOCK_REALTIME,0)==-1 && errno==ENOTSUP);
 CHECK(cordial_shim_timerfd_create(-1,0)==-1 && errno==EINVAL);
 CHECK(cordial_shim_timerfd_create(CLOCK_MONOTONIC,0x40000000)==-1 && errno==EINVAL);
 errno=77;int timer=cordial_shim_timerfd_create(CLOCK_MONOTONIC,O_NONBLOCK|O_CLOEXEC);
 CHECK(timer>=0 && errno==77 && !cordial_epoll_native_owned(timer));
 CHECK(fcntl(timer,F_GETFD)==FD_CLOEXEC);
 uint64_t count=0;CHECK(epoll_shim_read(timer,&count,8)==-1 && errno==EAGAIN);
 CHECK(epoll_shim_read(timer,&count,7)==-1 && errno==EINVAL);
 CHECK(epoll_shim_write(timer,&count,8)==-1 && errno==EINVAL);
 itimerspec value{},old{},remaining{};
 CHECK(cordial_shim_timerfd_gettime(timer,&remaining)==0 && !remaining.it_value.tv_sec && !remaining.it_value.tv_nsec);
 value.it_value.tv_nsec=30000000;
 CHECK(cordial_shim_timerfd_settime(timer,0,&value,&old)==0 && !old.it_value.tv_sec && !old.it_value.tv_nsec);
 CHECK(cordial_shim_timerfd_gettime(timer,&remaining)==0 && remaining.it_value.tv_nsec>0 && remaining.it_value.tv_nsec<=30000000);
 int queue=cordial_shim_epoll_create1(0);CHECK(queue>=0 && cordial_epoll_native_owned(queue));
 CordialEpollEvent event{1,0xfedcba9876543210ULL},ready{};
 #ifdef TIMER_EPOLL_TEST
 CHECK(cordial_shim_epoll_ctl(queue,1,timer,&event)==0);
#endif
 CHECK(wait_timer(queue,timer,1000)==1);
 CHECK(wait_timer(queue,timer,0)==1); // Level readiness survives until count read.
 CHECK(epoll_shim_read(timer,&count,8)==8 && count==1);
 CHECK(wait_timer(queue,timer,0)==0);
#ifdef TIMER_EPOLL_TEST
 event.events=1|0x40000000u;
 CHECK(cordial_shim_epoll_ctl(queue,3,timer,&event)==0);
 CHECK(cordial_shim_timerfd_settime(timer,0,&value,nullptr)==0);
 CHECK(wait_timer(queue,timer,1000)==1 && wait_timer(queue,timer,0)==0);
 CHECK(cordial_shim_epoll_ctl(queue,3,timer,&event)==0 && wait_timer(queue,timer,0)==1);
 CHECK(epoll_shim_read(timer,&count,8)==8 && count==1);
 event.events=1;CHECK(cordial_shim_epoll_ctl(queue,3,timer,&event)==0);
#endif
 value.it_interval.tv_nsec=10000000;value.it_value.tv_nsec=10000000;
 CHECK(cordial_shim_timerfd_settime(timer,0,&value,nullptr)==0);
 pause_ms(75);
 CHECK(epoll_shim_read(timer,&count,8)==8 && count>=5);
 value={};CHECK(cordial_shim_timerfd_settime(timer,0,&value,&old)==0 && old.it_interval.tv_nsec==10000000);
 CHECK(epoll_shim_read(timer,&count,8)==-1 && errno==EAGAIN);
 CHECK(wait_timer(queue,timer,0)==0);
 value.it_value.tv_sec=1; // Absolute monotonic deadline in the past.
 CHECK(cordial_shim_timerfd_settime(timer,1,&value,nullptr)==0);
 CHECK(wait_timer(queue,timer,1000)==1);
 CHECK(epoll_shim_read(timer,&count,8)==8 && count==1);
 value={};value.it_value.tv_nsec=10000000;
 CHECK(cordial_shim_timerfd_settime(timer,0,&value,nullptr)==0 && wait_timer(queue,timer,1000)==1);
 CHECK(epoll_shim_close(timer)==0 && cordial_shim_epoll_wait(queue,&ready,1,0)==0);
#ifdef TIMER_EPOLL_TEST
 for(int cycle=0;cycle<16;++cycle){
  timer=cordial_shim_timerfd_create(CLOCK_MONOTONIC,O_NONBLOCK);CHECK(timer>=0);
  CHECK(cordial_shim_epoll_ctl(queue,1,timer,&event)==0);
  value={};value.it_value.tv_nsec=2000000;
  CHECK(cordial_shim_timerfd_settime(timer,0,&value,nullptr)==0 && wait_timer(queue,timer,1000)==1);
  CHECK(epoll_shim_close(timer)==0 && cordial_shim_epoll_wait(queue,&ready,1,0)==0);
 }
#endif
 CHECK(epoll_shim_close(queue)==0);
 // A blocking read must wait for a real timer, without epoll involvement.
 timer=cordial_shim_timerfd_create(CLOCK_MONOTONIC,0);CHECK(timer>=0);
 value={};value.it_value.tv_nsec=20000000;
 CHECK(cordial_shim_timerfd_settime(timer,0,&value,nullptr)==0);
 CHECK(epoll_shim_read(timer,&count,8)==8 && count==1 && epoll_shim_close(timer)==0);
#ifdef TIMER_EPOLL_TEST
 fprintf(out,"PASS native timer epoll level/oneshot/rearm/count/disarm/pending-close; no Android timerfd exports\n");
#else
 fprintf(out,"PASS native monotonic timer create/relative/absolute/periodic/count/read/poll/disarm/close; no Android timerfd exports\n");
#endif
 if(out!=stdout)fclose(out);return 0;
}
