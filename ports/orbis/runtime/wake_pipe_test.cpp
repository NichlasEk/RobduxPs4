#include "wake_pipe.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
extern "C" int __real_pipe(int*),__real_close(int),__real_fcntl(int,int,...);
static int fail_step,step,live,cloexec_calls;
extern "C" void cordial_native_network_note(const char*,long,int){}
static bool fail(){if(++step!=fail_step)return false;errno=EACCES;return true;}
extern "C" int __wrap_pipe(int* p){if(fail())return -1;int r=__real_pipe(p);if(!r)live+=2;return r;}
extern "C" int __wrap_close(int fd){int r=__real_close(fd);if(!r)--live;errno=EBADF;return r;}
extern "C" int __wrap_fcntl(int fd,int command,...){
 int arg=0;if(command==F_SETFL||command==F_SETFD){va_list ap;va_start(ap,command);arg=va_arg(ap,int);va_end(ap);}
 if(command==F_SETFD){++cloexec_calls;
#ifdef CORDIAL_ORBIS
  errno=EINVAL;return -1; // Reproduce the physical console's rejection.
#endif
 }
 if(fail())return -1;return __real_fcntl(fd,command,arg);
}
int main(){
 int p[2]={-1,-1};assert(!cordial::create_wake_pipe(p));assert(live==2);int steps=step;
 for(int fd:p){assert(__real_fcntl(fd,F_GETFL,0)&O_NONBLOCK);
#ifdef CORDIAL_ORBIS
  assert(!cloexec_calls);
#else
  assert(__real_fcntl(fd,F_GETFD,0)&FD_CLOEXEC);
#endif
 }
 char c;assert(read(p[0],&c,1)==-1&&errno==EAGAIN);assert(write(p[1],"w",1)==1);assert(read(p[0],&c,1)==1&&c=='w');close(p[0]);close(p[1]);assert(!live);
 for(int i=1;i<=steps;++i){step=0;fail_step=i;p[0]=p[1]=-1;errno=0;assert(cordial::create_wake_pipe(p)==-1&&errno==EACCES);assert(!live&&p[0]==-1&&p[1]==-1);}
 puts("PASS wake pipe readiness, platform flags, failure cleanup and errno preservation");
}
