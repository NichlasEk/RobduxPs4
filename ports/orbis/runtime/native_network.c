/* PS4-only native socket boundary. File/pipe descriptors retain libc behavior.
 * sceNet descriptors share the process fd namespace; track only sockets we own.
 * No guest dup/exec provider exists: unsupported socket fcntl operations fail.
 */
#include <stddef.h>
#include <orbis/Net.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/uio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <poll.h>
#include <time.h>
#include <limits.h>
#include <stdio.h>
#include "native_network_trace.h"
#include "menu_profile.h"
#ifdef CORDIAL_ORBIS
void cordial_native_network_note(const char* operation,long value,int error){
 int saved=errno;char line[160];int n=snprintf(line,sizeof(line),"pid=%d op=%s result=%ld error=%d\n",getpid(),operation,value,error);
 if(n>0&&(size_t)n<sizeof(line)){int fd=open("/data/cordial-native-network.log",O_WRONLY|O_CREAT|O_APPEND,0644);if(fd>=0){write(fd,line,n);close(fd);}}errno=saved;
}
#endif
#define FD_LIMIT 65536
#define OWNED 0x10000
#define QUEUE 0x20000
static atomic_int descriptors[FD_LIMIT];
#include "socket_activity.inc"
extern int* net_error(void) __asm__("sceNetErrnoLoc");
static int result(int rc){if(rc<0){errno=*net_error();return -1;}return rc;}
int cordial_native_socket_owned(int fd){return fd>=0&&fd<FD_LIMIT&&(atomic_load(&descriptors[fd])&OWNED);}
extern int __real_close(int);
static int remember_kind(int fd,int flags,int kind){
 if(fd<0)return kind==OWNED?result(fd):fd;
 if(fd>=FD_LIMIT){if(kind==OWNED)sceNetSocketClose(fd);else __real_close(fd);errno=EMFILE;return -1;}
 atomic_store(&descriptors[fd],kind|flags);return fd;
}
static int remember(int fd,int flags){return remember_kind(fd,flags,OWNED);}
extern int __real_kqueue(void);
int __wrap_kqueue(void){return remember_kind(__real_kqueue(),0,QUEUE);}
extern int __real_socket(int,int,int);
extern int __real_close(int);
extern int __real_fcntl(int,int,...);
static void update_flags(int fd,int mask,int bits){
 int old=atomic_load(&descriptors[fd]);
 while(!atomic_compare_exchange_weak(&descriptors[fd],&old,(old&~mask)|bits)){}
}
int cordial_native_descriptor_fcntl(int fd,int cmd,int arg,int* out){
 if(fd<0||fd>=FD_LIMIT)return 0;
 int flags=atomic_load(&descriptors[fd]);
 if(!(flags&(OWNED|QUEUE)))return 0;
 switch(cmd){
 case F_GETFD:*out=(flags&FD_CLOEXEC);break;
 case F_SETFD:
  if(arg&~FD_CLOEXEC){errno=EINVAL;*out=-1;break;}
  update_flags(fd,FD_CLOEXEC,arg);*out=0;break;
 case F_GETFL:{if(flags&QUEUE){*out=O_RDWR|(flags&O_NONBLOCK);break;}int nb=0;unsigned size=sizeof(nb);*out=result(sceNetGetsockopt(fd,0xffff,0x1200,&nb,&size));if(*out==0)*out=O_RDWR|(nb?O_NONBLOCK:0);break;}
 case F_SETFL:{
  if(arg&~(O_ACCMODE|O_NONBLOCK)){errno=ENOTSUP;*out=-1;break;}
  if(flags&QUEUE){update_flags(fd,O_NONBLOCK,arg&O_NONBLOCK);*out=0;break;}
  int nb=!!(arg&O_NONBLOCK);*out=result(sceNetSetsockopt(fd,0xffff,0x1200,&nb,sizeof(nb)));break;}
 default:errno=ENOTSUP;*out=-1;break;
 }
 NET_NOTE("fcntl_command",cmd,*out<0?errno:0);NET_NOTE("fcntl_result",*out,*out<0?errno:0);
 return 1;
}
int __wrap_fcntl(int fd,int cmd,...){
 if(cmd==F_GETFD||cmd==F_GETFL||cmd==F_GETOWN){int out;if(cordial_native_descriptor_fcntl(fd,cmd,0,&out))return out;return __real_fcntl(fd,cmd);}
 va_list ap;va_start(ap,cmd);
 if(cmd==F_GETLK||cmd==F_SETLK||cmd==F_SETLKW){void* p=va_arg(ap,void*);va_end(ap);if(cordial_native_socket_owned(fd)){errno=ENOTSUP;return -1;}return __real_fcntl(fd,cmd,p);}
 int arg=va_arg(ap,int);va_end(ap);int out;if(cordial_native_descriptor_fcntl(fd,cmd,arg,&out))return out;return __real_fcntl(fd,cmd,arg);
}
int __wrap_socket(int family,int type,int protocol){
 if(family!=AF_INET&&family!=AF_INET6)return __real_socket(family,type,protocol);
 int base=type&~(SOCK_CLOEXEC|SOCK_NONBLOCK);
 if(base!=SOCK_STREAM&&base!=SOCK_DGRAM){errno=EPROTONOSUPPORT;return -1;}
 int fd=remember(sceNetSocket("cordial",family,base,protocol),(type&SOCK_CLOEXEC)?FD_CLOEXEC:0);
 if(fd>=0&&(type&SOCK_NONBLOCK)){int out;cordial_native_descriptor_fcntl(fd,F_SETFL,O_NONBLOCK,&out);if(out<0){int e=errno;sceNetSocketClose(fd);atomic_store(&descriptors[fd],0);errno=e;return -1;}}
 flow_open(fd,base);
 NET_NOTE("socket",fd,fd<0?errno:0);NET_NOTE("socket_family",family,0);NET_NOTE("socket_type",base,0);return fd;
}
int __wrap_close(int fd){unsigned id=flow_id(fd);int tracked=fd>=0&&fd<FD_LIMIT?atomic_load(&descriptors[fd]):0;int rc=(tracked&OWNED)?result(sceNetSocketClose(fd)):__real_close(fd);if(!rc && id){atomic_store(&flows[id].closed,1);atomic_fetch_add(&flows[id].changes,1);atomic_compare_exchange_strong(&flow_ids[fd],&id,0);}
 if(!rc&&(tracked&(OWNED|QUEUE)))atomic_store(&descriptors[fd],0);return rc;}
#define WRAP(name,params,args,native) extern int __real_##name params; int __wrap_##name params {if(!cordial_native_socket_owned(fd))return __real_##name args;int rc=result(native);NET_NOTE(#name,rc,rc<0?errno:0);return rc;}
extern int __real_connect(int,const struct sockaddr*,socklen_t);
int __wrap_connect(int fd,const struct sockaddr* a,socklen_t n){
 if(!cordial_native_socket_owned(fd))return __real_connect(fd,a,n);
 if(a&&n>=sizeof(struct sockaddr_in)&&a->sa_family==AF_INET){
  const unsigned char* bytes=(const unsigned char*)a;
  NET_NOTE("connect_port",((unsigned)bytes[2]<<8)|bytes[3],0);
  // Address category only; never record destinations, URLs or auth data.
  int category=bytes[4]==127?1:bytes[4]==10|| (bytes[4]==172&&bytes[5]>=16&&bytes[5]<=31)|| (bytes[4]==192&&bytes[5]==168)?2:bytes[4]==0?3:4;
  NET_NOTE("connect_address_kind",category,0);
 }
 unsigned id=flow_id(fd);flow_peer(id,a,n);
 int rc=result(sceNetConnect(fd,(OrbisNetSockaddr*)a,n));flow_note(id,3,rc,rc<0?errno:0,cordial_menu_profile_begin());NET_NOTE("connect",rc,rc<0?errno:0);return rc;
}
WRAP(bind,(int fd,const struct sockaddr* a,socklen_t n),(fd,a,n),sceNetBind(fd,(OrbisNetSockaddr*)a,n))
WRAP(listen,(int fd,int n),(fd,n),sceNetListen(fd,n))
WRAP(shutdown,(int fd,int how),(fd,how),sceNetShutdown(fd,how))
WRAP(getsockname,(int fd,struct sockaddr* a,socklen_t* n),(fd,a,n),sceNetGetsockname(fd,(OrbisNetSockaddr*)a,n))
WRAP(getpeername,(int fd,struct sockaddr* a,socklen_t* n),(fd,a,n),sceNetGetpeername(fd,(OrbisNetSockaddr*)a,n))
extern int __real_getsockopt(int,int,int,void*,socklen_t*);
int __wrap_getsockopt(int fd,int level,int opt,void* p,socklen_t* n){
 if(!cordial_native_socket_owned(fd))return __real_getsockopt(fd,level,opt,p,n);
 int rc=result(sceNetGetsockopt(fd,level,opt,p,n));NET_NOTE("getsockopt",rc,rc<0?errno:0);
 if(!rc&&level==SOL_SOCKET&&opt==SO_ERROR&&p&&n&&*n==sizeof(int)){int value;__builtin_memcpy(&value,p,sizeof(value));NET_NOTE("socket_pending_error",fd,value);}
 return rc;
}
WRAP(setsockopt,(int fd,int level,int opt,const void* p,socklen_t n),(fd,level,opt,p,n),sceNetSetsockopt(fd,level,opt,p,n))
extern int __real_accept(int,struct sockaddr*,socklen_t*);
int __wrap_accept(int fd,struct sockaddr* a,socklen_t* n){if(!cordial_native_socket_owned(fd))return __real_accept(fd,a,n);return remember(sceNetAccept(fd,(OrbisNetSockaddr*)a,n),0);}
#define IO(name,params,args,peer,native) extern ssize_t __real_##name params; ssize_t __wrap_##name params {if(!cordial_native_socket_owned(fd)){uint64_t begin=(#name[0]=='r'||#name[0]=='_')?cordial_menu_profile_begin():0;ssize_t rc=__real_##name args;cordial_menu_profile_file_read(begin,rc);return rc;}uint64_t start=cordial_menu_profile_begin();unsigned id=flow_id(fd);peer;int rc=result(native);int error=rc<0?errno:0;flow_note(id,(#name[0]=='r'||#name[0]=='_')?1:2,rc,error,start);cordial_menu_profile_network(#name[0]=='r'||#name[0]=='_',start,rc,error);NET_NOTE(#name,rc,error);return rc;}
IO(send,(int fd,const void* p,size_t n,int flags),(fd,p,n,flags),(void)0,sceNetSend(fd,p,n,flags))
IO(recv,(int fd,void* p,size_t n,int flags),(fd,p,n,flags),(void)0,sceNetRecv(fd,p,n,flags))
IO(sendto,(int fd,const void* p,size_t n,int flags,const struct sockaddr* a,socklen_t len),(fd,p,n,flags,a,len),flow_peer(id,a,len),sceNetSendto(fd,p,n,flags,(OrbisNetSockaddr*)a,len))
IO(recvfrom,(int fd,void* p,size_t n,int flags,struct sockaddr* a,socklen_t* len),(fd,p,n,flags,a,len),(void)0,sceNetRecvfrom(fd,p,n,flags,(OrbisNetSockaddr*)a,len))
IO(read,(int fd,void* p,size_t n),(fd,p,n),(void)0,sceNetRecv(fd,p,n,0))
IO(write,(int fd,const void* p,size_t n),(fd,p,n),(void)0,sceNetSend(fd,p,n,0))
IO(_read,(int fd,void* p,size_t n),(fd,p,n),(void)0,sceNetRecv(fd,p,n,0))
/* runtime/messages.cpp already supplies the native BSD message layout. */
IO(sendmsg,(int fd,const OrbisNetMsghdr* p,int flags),(fd,p,flags),if(id && p)flow_peer(id,p->msg_name,p->msg_namelen),sceNetSendmsg(fd,p,flags))
IO(recvmsg,(int fd,OrbisNetMsghdr* p,int flags),(fd,p,flags),(void)0,sceNetRecvmsg(fd,p,flags))
extern ssize_t __real_readv(int,const struct iovec*,int),__real_writev(int,const struct iovec*,int);
ssize_t __wrap_readv(int fd,const struct iovec* v,int n){if(!cordial_native_socket_owned(fd)){uint64_t start=cordial_menu_profile_begin();ssize_t rc=__real_readv(fd,v,n);cordial_menu_profile_file_read(start,rc);return rc;}OrbisNetMsghdr m={.msg_iov=(OrbisNetIovec*)v,.msg_iovlen=n};uint64_t start=cordial_menu_profile_begin();unsigned id=flow_id(fd);int rc=result(sceNetRecvmsg(fd,&m,0));flow_note(id,1,rc,rc<0?errno:0,start);cordial_menu_profile_network(1,start,rc,rc<0?errno:0);NET_NOTE("readv",rc,rc<0?errno:0);return rc;}
ssize_t __wrap_writev(int fd,const struct iovec* v,int n){if(!cordial_native_socket_owned(fd))return __real_writev(fd,v,n);OrbisNetMsghdr m={.msg_iov=(OrbisNetIovec*)v,.msg_iovlen=n};uint64_t start=cordial_menu_profile_begin();unsigned id=flow_id(fd);int rc=result(sceNetSendmsg(fd,&m,0));flow_note(id,2,rc,rc<0?errno:0,start);cordial_menu_profile_network(0,start,rc,rc<0?errno:0);NET_NOTE("writev",rc,rc<0?errno:0);return rc;}
extern ssize_t __real__readv(int,const struct iovec*,int);
ssize_t __wrap__readv(int fd,const struct iovec* v,int n){if(!cordial_native_socket_owned(fd)){uint64_t start=cordial_menu_profile_begin();ssize_t rc=__real__readv(fd,v,n);cordial_menu_profile_file_read(start,rc);return rc;}return __wrap_readv(fd,v,n);}
/* Mixed waits retain file/pipe readiness, sampling those at most 10 ms apart.
 * Network readiness comes from sceNetEpoll, never the rejected POSIX path. */
struct NetEvent {uint32_t events,pad;uint64_t ident,data;};
_Static_assert(sizeof(struct NetEvent)==24,"sceNet epoll event ABI");
extern int ep_create(const char*,int) __asm__("sceNetEpollCreate");
extern int ep_ctl(int,int,int,struct NetEvent*) __asm__("sceNetEpollControl");
extern int ep_wait(int,struct NetEvent*,int,int) __asm__("sceNetEpollWait");
extern int ep_destroy(int) __asm__("sceNetEpollDestroy");
extern int __real_poll(struct pollfd*,nfds_t,int);
struct Watch {int fd;unsigned events;};
static int compare_watch(const void* a,const void* b){int x=((const struct Watch*)a)->fd,y=((const struct Watch*)b)->fd;return (x>y)-(x<y);}
static int64_t millis(void){struct timespec t;if(clock_gettime(4,&t))return -1;return t.tv_sec*1000+t.tv_nsec/1000000;}
int __wrap_poll(struct pollfd* fds,nfds_t count,int timeout){
 if(count>65536){errno=EINVAL;return -1;}
 size_t networks=0;for(size_t i=0;i<count;++i)if(cordial_native_socket_owned(fds[i].fd))++networks;
 if(!networks)return __real_poll(fds,count,timeout);
 NET_NOTE("poll_enter",networks,0);
 struct pollfd stack_files[64];struct Watch stack_watches[64];struct NetEvent stack_events[64];
 struct pollfd* files=count<=64?stack_files:calloc(count,sizeof(*files));
 struct Watch* watches=count<=64?stack_watches:calloc(networks,sizeof(*watches));
 struct NetEvent* events=count<=64?stack_events:calloc(networks,sizeof(*events));
 if(!files||!watches||!events){
  if(files!=stack_files)free(files);
  if(watches!=stack_watches)free(watches);
  if(events!=stack_events)free(events);
  errno=ENOMEM;return -1;
 }
 int ep=-1,answer=-1,saved=0;size_t n=0,others=0;
 for(size_t i=0;i<count;++i){fds[i].revents=0;files[i]=fds[i];if(cordial_native_socket_owned(fds[i].fd)){watches[n++]=(struct Watch){fds[i].fd,((fds[i].events&0xc1)?1:0)|((fds[i].events&0x104)?2:0)|0x18};files[i].fd=-1;}else if(files[i].fd>=0)++others;}
 qsort(watches,n,sizeof(*watches),compare_watch);ep=ep_create("cordial-poll",0);if(ep<0){result(ep);goto done;}
 for(size_t i=0;i<n;){size_t j=i+1;unsigned flags=watches[i].events;while(j<n&&watches[j].fd==watches[i].fd)flags|=watches[j++].events;struct NetEvent ev={.events=flags,.data=(unsigned)watches[i].fd};if(result(ep_ctl(ep,1,watches[i].fd,&ev))<0)goto done;i=j;}
 int64_t start=millis();if(start<0)goto done;
 for(;;){
  answer=-1;
  int ready=others?__real_poll(files,count,0):0;if(ready<0)goto done;
  int64_t remaining=timeout<0?INT_MAX:(int64_t)timeout-(millis()-start);if(remaining<0)remaining=0;
  int wait=ready?0:(int)(remaining>INT_MAX/1000?INT_MAX/1000:remaining);if(others&&wait>10)wait=10;
  int got=result(ep_wait(ep,events,(int)networks,wait*1000));if(got<0)goto done;
  for(size_t i=0;i<count;++i){fds[i].revents=files[i].revents;for(int j=0;j<got;++j)if((int)events[j].data==fds[i].fd){unsigned e=events[j].events;fds[i].revents|=((e&1)?(fds[i].events&0xc1):0)|((e&2)?(fds[i].events&0x104):0)|(e&0x18);}}
  answer=0;for(size_t i=0;i<count;++i)answer+=fds[i].revents!=0;
  if(answer||timeout==0||(timeout>0&&millis()-start>=timeout))break;
 }
 done:saved=errno;NET_NOTE("poll_result",answer,answer<0?saved:0);if(answer>0){NET_NOTE("poll_ready",answer,0);}else if(answer<0){NET_NOTE("poll_error",answer,saved);}if(ep>=0)ep_destroy(ep);
 if(files!=stack_files)free(files);
 if(watches!=stack_watches)free(watches);
 if(events!=stack_events)free(events);
 errno=saved;return answer;
}
