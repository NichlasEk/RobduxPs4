#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
extern ssize_t __read_chk(int,void*,size_t,size_t);
extern ssize_t __write_chk(int,const void*,size_t,size_t);
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_event_counter_cases;
static int ownership_test(void);
static int readiness(int fd,int expected){
    struct pollfd p={fd,POLLIN|POLLOUT,0};errno=77;
    CHECK(poll(&p,1,0)==!!expected&&p.revents==expected&&errno==77);
    CHECK(fd<1024);fd_set r,w;FD_ZERO(&r);FD_ZERO(&w);FD_SET(fd,&r);FD_SET(fd,&w);struct timeval t={0,0};
    CHECK(select(fd+1,&r,&w,0,&t)==!!(expected&POLLIN)+!!(expected&POLLOUT));
    CHECK(!!FD_ISSET(fd,&r)==!!(expected&POLLIN)&&!!FD_ISSET(fd,&w)==!!(expected&POLLOUT));return 0;
}
struct Writer {int fd,delay;uint64_t value;ssize_t result;atomic_int started,done;};
static void* writer(void* pointer){struct Writer* w=pointer;atomic_store(&w->started,1);if(w->delay){struct timespec t={0,30000000};nanosleep(&t,0);}w->result=write(w->fd,&w->value,8);atomic_store(&w->done,1);return 0;}
int cordial_event_counter_test(void){
    for(int mode=0;mode<8;mode++){
        int flags=(mode&1?EFD_SEMAPHORE:0)|(mode&2?EFD_NONBLOCK:0)|(mode&4?EFD_CLOEXEC:0);
        errno=77;int fd=eventfd(2,flags);CHECK(fd>=0&&errno==77);
        CHECK(fcntl(fd,F_GETFL)==(O_RDWR|(flags&EFD_NONBLOCK)));
        CHECK(!!(fcntl(fd,F_GETFD)&FD_CLOEXEC)==!!(flags&EFD_CLOEXEC));
        CHECK(!fcntl(fd,F_SETFL,O_NONBLOCK)&&fcntl(fd,F_GETFL)==(O_RDWR|O_NONBLOCK));
        CHECK(!fcntl(fd,F_SETFD,0)&&fcntl(fd,F_GETFD)==0);CHECK(!fcntl(fd,F_SETFD,FD_CLOEXEC)&&fcntl(fd,F_GETFD)==FD_CLOEXEC);
        CHECK(!fcntl(fd,F_SETFL,O_NONBLOCK|O_APPEND|O_ASYNC)&&fcntl(fd,F_GETFL)==(O_RDWR|O_NONBLOCK|O_APPEND));
        errno=77;CHECK(fcntl(fd,F_SETFL,O_DIRECT)==-1&&errno==EINVAL&&fcntl(fd,F_GETFL)==(O_RDWR|O_NONBLOCK|O_APPEND));
        CHECK(!fcntl(fd,F_SETFL,O_NONBLOCK));
        int rc=readiness(fd,POLLIN|POLLOUT);if(rc)return rc;
        struct {uint64_t value,tail;} out={0,0x123456789abcdef0ULL};errno=77;
        CHECK(read(fd,&out,16)==8&&out.value==(mode&1?1:2)&&out.tail==0x123456789abcdef0ULL&&errno==77);
        if(mode&1){rc=readiness(fd,POLLIN|POLLOUT);if(rc)return rc;CHECK(read(fd,&out.value,8)==8&&out.value==1);}
        rc=readiness(fd,POLLOUT);if(rc)return rc;errno=77;CHECK(read(fd,&out.value,8)==-1&&errno==EAGAIN);
        uint64_t value=5;CHECK(write(fd,&value,8)==8);value=7;CHECK(write(fd,&value,8)==8);
        for(int i=0;i<(mode&1?12:1);i++)CHECK(read(fd,&out.value,8)==8&&out.value==(mode&1?1:12));
        value=0;CHECK(write(fd,&value,8)==8);rc=readiness(fd,POLLOUT);if(rc)return rc;
        errno=77;CHECK(write(fd,&value,7)==-1&&errno==EINVAL);CHECK(write(fd,&out,16)==-1&&errno==EINVAL);
        CHECK(read(fd,&out,7)==-1&&errno==EINVAL);value=UINT64_MAX;CHECK(write(fd,&value,8)==-1&&errno==EINVAL);
        CHECK(!close(fd));errno=77;CHECK(read(fd,&value,8)==-1&&errno==EBADF);cordial_event_counter_cases++;
    }
    int fd=eventfd(0,EFD_NONBLOCK);CHECK(fd>=0);uint64_t value=UINT64_MAX-1,out;
    CHECK(write(fd,&value,8)==8);int rc=readiness(fd,POLLIN);if(rc)return rc;
    value=1;errno=77;CHECK(write(fd,&value,8)==-1&&errno==EAGAIN);
    CHECK(read(fd,&out,8)==8&&out==UINT64_MAX-1);rc=readiness(fd,POLLOUT);if(rc)return rc;
    errno=77;CHECK(read(fd,0,8)==-1&&errno==EAGAIN);value=2;CHECK(write(fd,&value,8)==8);
    errno=77;CHECK(read(fd,0,8)==-1&&errno==EFAULT);CHECK(read(fd,&out,8)==-1&&errno==EAGAIN);
    errno=77;CHECK(write(fd,0,8)==-1&&errno==EFAULT);
    CHECK(!fcntl(fd,F_SETFL,0));struct Writer delayed={fd,1,3,-1,0,0};pthread_t thread;CHECK(!pthread_create(&thread,0,writer,&delayed));
    CHECK(read(fd,&out,8)==8&&out==3);CHECK(!pthread_join(thread,0)&&delayed.result==8);
    value=UINT64_MAX-2;CHECK(write(fd,&value,8)==8);rc=readiness(fd,POLLIN|POLLOUT);if(rc)return rc;
    struct Writer blocked={fd,0,2,-1,0,0};CHECK(!pthread_create(&thread,0,writer,&blocked));
    while(!atomic_load(&blocked.started)){struct timespec pause={0,1000000};nanosleep(&pause,0);}
    struct timespec pause={0,30000000};nanosleep(&pause,0);CHECK(!atomic_load(&blocked.done));
    CHECK(read(fd,&out,8)==8&&out==UINT64_MAX-2);CHECK(!pthread_join(thread,0)&&blocked.result==8);
    CHECK(read(fd,&out,8)==8&&out==2);CHECK(!close(fd));
    // Fortified aliases must dispatch through the central managed descriptor path.
    fd=eventfd(0,EFD_NONBLOCK);CHECK(fd>=0);value=19;
    CHECK(__write_chk(fd,&value,8,sizeof(value))==8);
    CHECK(__read_chk(fd,&out,8,sizeof(out))==8&&out==19);
    errno=77;CHECK(__read_chk(fd,&out,8,sizeof(out))==-1&&errno==EAGAIN);
    CHECK(!close(fd));
    // An unrelated stream socket still uses ordinary descriptor semantics.
    int pipefd[2];CHECK(!socketpair(AF_UNIX,SOCK_STREAM,0,pipefd));char sent='q',received=0;
    CHECK(__write_chk(pipefd[1],&sent,1,1)==1);
    CHECK(__read_chk(pipefd[0],&received,1,1)==1&&received==sent);
    CHECK(!close(pipefd[0])&&!close(pipefd[1]));
    errno=77;CHECK(eventfd(0,0x40000000)==-1&&errno==EINVAL);return ownership_test();
}

static int ownership_test(void){
    int fd=eventfd(9,EFD_NONBLOCK);CHECK(fd>=0);
    int value=123;errno=77;
    CHECK(ioctl(fd,FIONREAD,&value)==-1&&errno==ENOTTY&&value==123);
    CHECK(ioctl(fd,FIONREAD,(void*)0)==-1&&errno==ENOTTY);
    CHECK(ioctl(fd,0x5401,(void*)0)==-1&&errno==ENOTTY);
    CHECK(ioctl(fd,0x12345678)==-1&&errno==ENOTTY);
    CHECK(!fcntl(fd,F_SETFL,O_NONBLOCK|O_APPEND));
    value=0;CHECK(!ioctl(fd,FIONBIO,&value)&&fcntl(fd,F_GETFL)==(O_RDWR|O_APPEND));
    value=1;CHECK(!ioctl(fd,FIONBIO,&value)&&fcntl(fd,F_GETFL)==(O_RDWR|O_APPEND|O_NONBLOCK));
    CHECK(ioctl(fd,FIONBIO,(void*)0)==-1&&errno==EFAULT);
    CHECK(!ioctl(fd,0x5451)&&fcntl(fd,F_GETFD)==FD_CLOEXEC);
    CHECK(!ioctl(fd,0x5450)&&fcntl(fd,F_GETFD)==0);
    struct sockaddr_in address={0};address.sin_family=AF_INET;socklen_t length=sizeof(address);
    CHECK(bind(fd,(void*)&address,length)==-1&&errno==ENOTSOCK);
    CHECK(connect(fd,(void*)&address,length)==-1&&errno==ENOTSOCK);
    CHECK(listen(fd,1)==-1&&errno==ENOTSOCK);
    CHECK(shutdown(fd,SHUT_RDWR)==-1&&errno==ENOTSOCK);
    CHECK(accept(fd,0,0)==-1&&errno==ENOTSOCK);
    CHECK(accept4(fd,0,0,SOCK_NONBLOCK)==-1&&errno==ENOTSOCK);
    CHECK(getsockname(fd,(void*)&address,&length)==-1&&errno==ENOTSOCK);
    CHECK(getpeername(fd,(void*)&address,&length)==-1&&errno==ENOTSOCK);
    length=sizeof(value);CHECK(getsockopt(fd,SOL_SOCKET,SO_TYPE,&value,&length)==-1&&errno==ENOTSOCK);
    CHECK(setsockopt(fd,SOL_SOCKET,SO_KEEPALIVE,&value,sizeof(value))==-1&&errno==ENOTSOCK);
    uint64_t counter=0;
    CHECK(sendto(fd,&counter,8,MSG_DONTWAIT,0,0)==-1&&errno==ENOTSOCK);
    CHECK(recvfrom(fd,&counter,8,MSG_DONTWAIT,0,0)==-1&&errno==ENOTSOCK);
    struct iovec vector={&counter,8};struct msghdr message={0};message.msg_iov=&vector;message.msg_iovlen=1;
    CHECK(sendmsg(fd,&message,MSG_DONTWAIT)==-1&&errno==ENOTSOCK);
    CHECK(recvmsg(fd,&message,MSG_DONTWAIT)==-1&&errno==ENOTSOCK);
    struct mmsghdr batch={0};batch.msg_hdr=message;
    CHECK(sendmmsg(fd,&batch,1,MSG_DONTWAIT)==-1&&errno==ENOTSOCK);
    CHECK(recvmmsg(fd,&batch,1,MSG_DONTWAIT,0)==-1&&errno==ENOTSOCK);
    // Rejections must not consume the readiness byte or disconnect the pair.
    int rc=readiness(fd,POLLIN|POLLOUT);if(rc)return rc;
    CHECK(read(fd,&counter,8)==8&&counter==9);
    rc=readiness(fd,POLLOUT);if(rc)return rc;
    errno=77;CHECK(read(fd,&counter,8)==-1&&errno==EAGAIN);
    counter=11;CHECK(write(fd,&counter,8)==8);CHECK(read(fd,&counter,8)==8&&counter==11);
    CHECK(!close(fd));return 0;
}
