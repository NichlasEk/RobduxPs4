#define _GNU_SOURCE 1
#include <sys/timerfd.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <stdio.h>
_Static_assert(sizeof(struct itimerspec)==32 && offsetof(struct itimerspec,it_value)==16,"Android timer ABI");
_Static_assert(TFD_NONBLOCK==0x800 && TFD_CLOEXEC==0x80000 && TFD_TIMER_ABSTIME==1,"Android timer flags");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_timer_test(void){
 CHECK(timerfd_create(CLOCK_REALTIME,0)==-1 && errno==ENOTSUP);
 CHECK(timerfd_create(-1,0)==-1 && errno==EINVAL);
 CHECK(timerfd_create(CLOCK_MONOTONIC,1)==-1 && errno==EINVAL);
 errno=77;int fd=timerfd_create(CLOCK_MONOTONIC,TFD_NONBLOCK|TFD_CLOEXEC);
 CHECK(fd>=0 && errno==77 && fcntl(fd,F_GETFD)==FD_CLOEXEC);
 CHECK(fcntl(fd,F_GETFL)==(O_RDWR|O_NONBLOCK));
 uint64_t count=0;struct itimerspec value={0},old={0};
 CHECK(read(fd,&count,8)==-1 && errno==EAGAIN);
 CHECK(read(fd,&count,7)==-1 && errno==EINVAL);
 CHECK(read(fd,0,8)==-1 && errno==EFAULT);
 CHECK(write(fd,&count,8)==-1 && errno==EINVAL);
 CHECK(pread(fd,&count,8,0)==-1 && errno==ESPIPE);
 CHECK(pwrite(fd,&count,8,0)==-1 && errno==ESPIPE);
 CHECK(lseek(fd,123,SEEK_SET)==0 && fsync(fd)==-1 && errno==EINVAL);
 CHECK(ftruncate(fd,0)==-1 && errno==EINVAL);
 CHECK(fdopen(fd,"r")==0 && errno==ENOTSUP);
 struct stat st;CHECK(fstat(fd,&st)==-1 && errno==ENOTSUP);
 CHECK(timerfd_gettime(fd,0)==-1 && errno==EFAULT);
 CHECK(timerfd_settime(fd,0,0,0)==-1 && errno==EFAULT);
 CHECK(timerfd_settime(fd,4,&value,0)==-1 && errno==EINVAL);
 value.it_value.tv_nsec=1000000000;CHECK(timerfd_settime(fd,0,&value,0)==-1 && errno==EINVAL);
 value.it_value.tv_nsec=0;value.it_value.tv_sec=-1;CHECK(timerfd_settime(fd,0,&value,0)==-1 && errno==EINVAL);
 value=(struct itimerspec){0};
 int queue=epoll_create1(0);CHECK(queue>=0);
 CHECK(timerfd_gettime(queue,&old)==-1 && errno==EINVAL);
 CHECK(timerfd_gettime(-1,&old)==-1 && errno==EBADF);
 struct epoll_event event={.events=EPOLLIN,.data.u64=0xfedcba9876543210ULL},ready={0};
 CHECK(epoll_ctl(queue,EPOLL_CTL_ADD,fd,&event)==0);
 value.it_value.tv_nsec=20000000;errno=77;
 CHECK(timerfd_settime(fd,0,&value,&old)==0 && errno==77 && old.it_value.tv_sec==0 && old.it_value.tv_nsec==0);
 CHECK(epoll_wait(queue,&ready,1,1000)==1 && ready.events==EPOLLIN && ready.data.u64==event.data.u64);
 CHECK(epoll_wait(queue,&ready,1,0)==1);
 struct pollfd p={.fd=fd,.events=POLLIN};CHECK(poll(&p,1,0)==1 && p.revents==POLLIN);
 errno=77;CHECK(read(fd,&count,8)==8 && count==1 && errno==77);
 CHECK(epoll_wait(queue,&ready,1,0)==0 && poll(&p,1,0)==0);
 value.it_interval.tv_nsec=10000000;value.it_value.tv_nsec=10000000;
 CHECK(timerfd_settime(fd,0,&value,0)==0);
 struct timespec delay={0,75000000};CHECK(nanosleep(&delay,0)==0);
 CHECK(read(fd,&count,8)==8 && count>=3);
 CHECK(timerfd_gettime(fd,&old)==0 && old.it_interval.tv_nsec==10000000);
 value=(struct itimerspec){0};CHECK(timerfd_settime(fd,0,&value,&value)==0 && value.it_interval.tv_nsec==10000000);
 CHECK(epoll_wait(queue,&ready,1,0)==0 && read(fd,&count,8)==-1 && errno==EAGAIN);
 value=(struct itimerspec){0};value.it_value.tv_nsec=1;
 CHECK(timerfd_settime(fd,TFD_TIMER_ABSTIME,&value,0)==0 && epoll_wait(queue,&ready,1,1000)==1);
 CHECK(read(fd,&count,8)==8 && count==1);
 CHECK(fcntl(fd,F_SETFL,0)==0 && fcntl(fd,F_GETFL)==O_RDWR);
 value.it_value.tv_nsec=20000000;CHECK(timerfd_settime(fd,0,&value,0)==0);
 CHECK(read(fd,&count,8)==8 && count==1); // Real blocking read.
 CHECK(fcntl(fd,F_SETFL,O_NONBLOCK)==0 && read(fd,&count,8)==-1 && errno==EAGAIN);
 CHECK(fcntl(fd,F_GETFD)==FD_CLOEXEC);
 int nonblock=0;CHECK(ioctl(fd,FIONBIO,&nonblock)==0 && fcntl(fd,F_GETFL)==O_RDWR);
 nonblock=1;CHECK(ioctl(fd,FIONBIO,&nonblock)==0 && fcntl(fd,F_GETFL)==(O_RDWR|O_NONBLOCK));
 CHECK(ioctl(fd,FIONREAD,&nonblock)==-1 && errno==ENOTTY);
 CHECK(ioctl(fd,FIONBIO,(void*)0)==-1 && errno==EFAULT);
 CHECK(ioctl(fd,FIONCLEX)==0 && fcntl(fd,F_GETFD)==0);
 CHECK(ioctl(fd,FIOCLEX)==0 && fcntl(fd,F_GETFD)==FD_CLOEXEC);
 CHECK(timerfd_settime(fd,0,&value,0)==0 && poll(&p,1,1000)==1 && p.revents==POLLIN);
 CHECK(read(fd,&count,8)==8 && count==1);
 CHECK(timerfd_settime(fd,0,&value,0)==0);
 fd_set reads;FD_ZERO(&reads);FD_SET(fd,&reads);struct timeval timeout={1,0};
 CHECK(select(fd+1,&reads,0,0,&timeout)==1 && FD_ISSET(fd,&reads));
 CHECK(read(fd,&count,8)==8 && count==1);
 FD_ZERO(&reads);FD_SET(fd,&reads);timeout=(struct timeval){0,0};
 CHECK(select(fd+1,&reads,0,0,&timeout)==0 && !FD_ISSET(fd,&reads));
 // Mixed anonymous/native descriptors retain select's per-set return count.
 int pair[2];CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0 && write(pair[1],"x",1)==1);
 CHECK(timerfd_settime(fd,0,&value,0)==0 && epoll_wait(queue,&ready,1,1000)==1);
 fd_set writes;FD_ZERO(&writes);FD_SET(pair[0],&writes);
 FD_ZERO(&reads);FD_SET(fd,&reads);FD_SET(pair[0],&reads);timeout=(struct timeval){0,0};
 CHECK(select((fd>pair[0]?fd:pair[0])+1,&reads,&writes,0,&timeout)==3);
 CHECK(FD_ISSET(fd,&reads) && FD_ISSET(pair[0],&reads) && FD_ISSET(pair[0],&writes));
 CHECK(read(fd,&count,8)==8 && count==1 && close(pair[0])==0 && close(pair[1])==0);
 CHECK(timerfd_settime(fd,0,&value,0)==0 && epoll_wait(queue,&ready,1,1000)==1);
 CHECK(close(fd)==0 && epoll_wait(queue,&ready,1,0)==0);
 CHECK(timerfd_gettime(fd,&old)==-1 && errno==EBADF);
 CHECK(close(queue)==0);
 fd=timerfd_create(CLOCK_MONOTONIC,0);CHECK(fd>=0 && fcntl(fd,F_GETFD)==0 && close(fd)==0);
 return 0;
}
