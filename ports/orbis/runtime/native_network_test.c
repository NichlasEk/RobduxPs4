/* Host contract test: actual pipes/socket descriptors, mocked sceNet entrypoints.
 * This is not physical-console evidence. */
#include <stddef.h>
#include <orbis/Net.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
extern int __real_socket(int,int,int),__real_fcntl(int,int,...),__real_close(int);
extern int __real_poll(struct pollfd*,nfds_t,int);
extern int cordial_native_socket_owned(int);
static int net_errno,fail_wait,fail_set;
int* mock_errno(void) __asm__("sceNetErrnoLoc");
int* mock_errno(void){return &net_errno;}
int sceNetSocket(const char* name,int f,int t,int p){(void)name;return __real_socket(f,t,p);}
int sceNetSocketClose(int fd){return __real_close(fd);}
int sceNetSetsockopt(int fd,int level,int opt,const void* p,unsigned size){
 assert(level==0xffff&&opt==0x1200&&size==4);if(fail_set){net_errno=EACCES;return -42;}
 int old=__real_fcntl(fd,F_GETFL);return __real_fcntl(fd,F_SETFL,*(const int*)p?old|O_NONBLOCK:old&~O_NONBLOCK);
}
int sceNetGetsockopt(int fd,int level,int opt,void* p,unsigned* size){assert(level==0xffff&&opt==0x1200&&*size==4);*(int*)p=!!(__real_fcntl(fd,F_GETFL)&O_NONBLOCK);return 0;}
struct NetEvent {uint32_t events,pad;uint64_t ident,data;};
static struct pollfd watches[8];static int watched;
int mock_create(const char*,int) __asm__("sceNetEpollCreate");
int mock_ctl(int,int,int,struct NetEvent*) __asm__("sceNetEpollControl");
int mock_wait(int,struct NetEvent*,int,int) __asm__("sceNetEpollWait");
int mock_destroy(int) __asm__("sceNetEpollDestroy");
int mock_create(const char* name,int flags){(void)name;(void)flags;watched=0;return 123;}
int mock_ctl(int ep,int op,int fd,struct NetEvent* ev){assert(ep==123&&op==1&&watched<8);watches[watched++]=(struct pollfd){fd,((ev->events&1)?POLLIN:0)|((ev->events&2)?POLLOUT:0),0};return 0;}
int mock_wait(int ep,struct NetEvent* ev,int max,int us){assert(ep==123);if(fail_wait){net_errno=EBADF;return -42;}int rc=__real_poll(watches,watched,(us+999)/1000);assert(rc>=0&&rc<=max);int out=0;for(int i=0;i<watched;i++)if(watches[i].revents){ev[out++]=(struct NetEvent){.events=((watches[i].revents&POLLIN)?1:0)|((watches[i].revents&POLLOUT)?2:0),.data=(unsigned)watches[i].fd};}return out;}
int mock_destroy(int ep){assert(ep==123);return 0;}
int __wrap_kqueue(void);
int kqueue(void){int p[2];assert(!pipe(p));__real_close(p[1]);return p[0];}
int main(void){
 int q=__wrap_kqueue();assert(q>=0&&!cordial_native_socket_owned(q));assert(!fcntl(q,F_GETFD));assert(!fcntl(q,F_SETFD,FD_CLOEXEC)&&fcntl(q,F_GETFD)==FD_CLOEXEC);assert(!close(q));
 int fd=socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);assert(fd>=0&&cordial_native_socket_owned(fd));
 assert(fcntl(fd,F_GETFL)&O_NONBLOCK);assert(fcntl(fd,F_GETFD)==FD_CLOEXEC);
 assert(!fcntl(fd,F_SETFD,0)&&!fcntl(fd,F_GETFD));assert(!fcntl(fd,F_SETFL,O_RDWR)&&!(fcntl(fd,F_GETFL)&O_NONBLOCK));
 fail_set=1;assert(fcntl(fd,F_SETFL,O_NONBLOCK)==-1&&errno==EACCES);fail_set=0;
 assert(fcntl(fd,F_DUPFD,0)==-1&&errno==ENOTSUP);
 int pipefd[2];assert(!pipe(pipefd));assert(!cordial_native_socket_owned(pipefd[0]));assert(!fcntl(pipefd[0],F_SETFL,O_NONBLOCK));
 assert(write(pipefd[1],"x",1)==1);struct pollfd p[4]={{fd,POLLOUT,0},{pipefd[0],POLLIN,0},{fd,POLLOUT,0},{-1,POLLIN,0}};
 assert(poll(p,4,100)==3&&p[0].revents==POLLOUT&&p[1].revents==POLLIN&&p[2].revents==POLLOUT&&!p[3].revents);
 char b;assert(read(pipefd[0],&b,1)==1&&b=='x');p[0].events=POLLIN;p[2].events=POLLIN;assert(!poll(p,4,15));
 fail_wait=1;assert(poll(p,4,15)==-1&&errno==EBADF);fail_wait=0;
 assert(!close(fd)&&!cordial_native_socket_owned(fd));assert(!close(pipefd[0])&&!close(pipefd[1]));
 int reuse[2];assert(!pipe(reuse));assert(!cordial_native_socket_owned(reuse[0]));assert(write(reuse[1],"y",1)==1&&read(reuse[0],&b,1)==1&&b=='y');close(reuse[0]);close(reuse[1]);
 puts("PASS native socket flags/errors/unsupported dup/mixed poll/duplicates/timeout/close/fd reuse");
}
