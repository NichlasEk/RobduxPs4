#include <sys/select.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/time.h>
#include <poll.h>
#include <pthread.h>
#include <time.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
union Address {struct sockaddr base;struct sockaddr_in v4;struct sockaddr_in6 v6;unsigned char bytes[128];};
static int exercise(int family){
    int sender=socket(family,SOCK_DGRAM,0),receiver=socket(family,SOCK_DGRAM,0);CHECK(sender>=0&&receiver>=0);
    union Address target={0},source={0};socklen_t length;
    if(family==AF_INET){target.v4.sin_family=family;target.v4.sin_addr.s_addr=htonl(0x7f000001);length=sizeof(target.v4);}
    else {target.v6.sin6_family=family;target.v6.sin6_addr=in6addr_loopback;length=sizeof(target.v6);}
    CHECK(!bind(receiver,&target.base,length));socklen_t n=sizeof(target);CHECK(!getsockname(receiver,&target.base,&n)&&n==length);
    struct iovec out[3]={{"abc",3},{0,0},{"defghijk",8}};
    struct msghdr sent={0};sent.msg_name=&target;sent.msg_namelen=length;sent.msg_iov=out;sent.msg_iovlen=3;sent.msg_flags=0x5555;
    struct msghdr saved=sent;errno=77;CHECK(sendmsg(sender,&sent,MSG_NOSIGNAL)==11&&errno==77&&!memcmp(&saved,&sent,sizeof(sent)));
    struct pollfd ready={receiver,POLLIN,0};CHECK(poll(&ready,1,1000)==1&&(ready.revents&POLLIN));
    socklen_t source_length=sizeof(source);CHECK(!getsockname(sender,&source.base,&source_length));
    unsigned char a[5]={0xa5},b[12]={0xa5};memset(a,0xa5,5);memset(b,0xa5,12);
    struct iovec in[2]={{a+1,3},{b+1,8}};union Address from;memset(&from,0xa5,sizeof(from));
    struct msghdr got={0};got.msg_name=&from;got.msg_namelen=3;got.msg_iov=in;got.msg_iovlen=2;
    errno=77;CHECK(recvmsg(receiver,&got,MSG_PEEK)==11&&errno==77);
    CHECK(!memcmp(a+1,"abc",3)&&!memcmp(b+1,"defghijk",8)&&a[0]==0xa5&&a[4]==0xa5&&b[0]==0xa5&&b[9]==0xa5);
    CHECK(got.msg_namelen==length&&!memcmp(from.bytes,source.bytes,3)&&from.bytes[3]==0xa5);
    CHECK(got.msg_controllen==0&&got.msg_flags==0);
    got.msg_name=0;got.msg_namelen=123;in[0].iov_len=1;in[1].iov_len=1;
    CHECK(recvmsg(receiver,&got,0)==2&&(got.msg_flags&MSG_TRUNC)&&got.msg_namelen==0);
    errno=0;CHECK(recvmsg(receiver,&got,MSG_DONTWAIT)==-1&&errno==EAGAIN);
    int enabled=1;CHECK(!setsockopt(receiver,SOL_SOCKET,SO_TIMESTAMP,&enabled,4));n=4;enabled=0;CHECK(!getsockopt(receiver,SOL_SOCKET,SO_TIMESTAMP,&enabled,&n)&&enabled==1);
    struct timeval before,after;CHECK(!gettimeofday(&before,0));
    for(size_t capacity=0;capacity<=40;++capacity){
        CHECK(sendmsg(sender,&sent,0)==11);
        union {struct cmsghdr align;unsigned char bytes[80];} controls;memset(&controls,0xa5,sizeof(controls));
        got.msg_iovlen=2;got.msg_control=controls.bytes+8;got.msg_controllen=capacity;got.msg_flags=0x5555;
        CHECK(recvmsg(receiver,&got,0)==2);CHECK(got.msg_flags&MSG_TRUNC);
        CHECK(!!(got.msg_flags&MSG_CTRUNC)==(capacity<32));
        size_t used=capacity<16?0:(capacity<32?capacity:32);CHECK(got.msg_controllen==used);
        for(size_t j=0;j<8;++j)CHECK(controls.bytes[j]==0xa5);
        for(size_t j=8+used;j<sizeof(controls);++j)CHECK(controls.bytes[j]==0xa5);
        if(used>=16){struct cmsghdr* h=(struct cmsghdr*)(controls.bytes+8);CHECK(h->cmsg_len==used&&h->cmsg_level==SOL_SOCKET&&h->cmsg_type==SCM_TIMESTAMP);}
        if(used==32){struct timeval stamp;memcpy(&stamp,controls.bytes+24,16);CHECK(!gettimeofday(&after,0));CHECK(stamp.tv_sec>=before.tv_sec&&stamp.tv_sec<=after.tv_sec&&stamp.tv_usec>=0&&stamp.tv_usec<1000000);}
    }
    enabled=0;CHECK(!setsockopt(receiver,SOL_SOCKET,SO_TIMESTAMP,&enabled,4));
    sent.msg_iovlen=0;CHECK(sendmsg(sender,&sent,0)==0);got.msg_control=0;got.msg_controllen=0;CHECK(recvmsg(receiver,&got,0)==0);
    sent.msg_iovlen=1025;errno=0;CHECK(sendmsg(sender,&sent,0)==-1&&errno==EMSGSIZE);
    sent.msg_iovlen=1;out[0].iov_len=SIZE_MAX;CHECK(sendmsg(sender,&sent,0)==-1&&errno==EMSGSIZE);out[0].iov_len=3;
    sent.msg_control=&enabled;sent.msg_controllen=4;CHECK(sendmsg(sender,&sent,0)==-1&&errno==EOPNOTSUPP);
    CHECK(!close(sender)&&!close(receiver));return 0;
}
struct Delivery {int fd;struct msghdr message;int result;};
static void* deliver(void* argument){struct Delivery* d=argument;struct timespec delay={0,10000000};nanosleep(&delay,0);d->result=sendmsg(d->fd,&d->message,0);return 0;}
static long long tick(void){struct timespec value;if(clock_gettime(CLOCK_MONOTONIC,&value))return -1;return value.tv_sec*1000000000LL+value.tv_nsec;}
extern unsigned cordial_probe_message_waiters(int) __attribute__((weak));
struct Waiting {int fd,result;short events;long long elapsed;};
static void* wait_error(void* argument){struct Waiting* w=argument;struct pollfd p={w->fd,0,0};long long start=tick();w->result=poll(&p,1,600);w->elapsed=tick()-start;w->events=p.revents;return 0;}
static void* select_error(void* argument){struct Waiting* w=argument;fd_set set;FD_ZERO(&set);FD_SET(w->fd,&set);struct timeval timeout={0,600000};long long start=tick();w->result=select(w->fd+1,&set,0,0,&timeout);w->elapsed=tick()-start;w->events=FD_ISSET(w->fd,&set);return 0;}
static int batches(int family){
    int sender=socket(family,SOCK_DGRAM,0),receiver=socket(family,SOCK_DGRAM,0);CHECK(sender>=0&&receiver>=0);
    union Address target={0};socklen_t length;
    if(family==AF_INET){target.v4.sin_family=family;target.v4.sin_addr.s_addr=htonl(0x7f000001);length=sizeof(target.v4);}
    else {target.v6.sin6_family=family;target.v6.sin6_addr=in6addr_loopback;length=sizeof(target.v6);}
    CHECK(!bind(receiver,&target.base,length));socklen_t n=sizeof(target);CHECK(!getsockname(receiver,&target.base,&n));
    char payload[4][4]={{'a','b','c',0},{'d','e','f',0},{'g','h','i',0},{'j','k','l',0}},received[4][4];
    struct iovec sends[4],reads[4];struct mmsghdr outgoing[4]={0},incoming[4]={0};
    for(int i=0;i<4;++i){sends[i]=(struct iovec){payload[i],3};reads[i]=(struct iovec){received[i],4};
        outgoing[i].msg_hdr=(struct msghdr){.msg_name=&target,.msg_namelen=length,.msg_iov=&sends[i],.msg_iovlen=1};
        incoming[i].msg_hdr=(struct msghdr){.msg_iov=&reads[i],.msg_iovlen=1};outgoing[i].msg_len=incoming[i].msg_len=0x55555555;}
    outgoing[3].msg_hdr.msg_iovlen=1025;errno=77;
    CHECK(sendmmsg(sender,outgoing,4,MSG_NOSIGNAL)==3&&errno==77);
    for(int i=0;i<3;++i)CHECK(outgoing[i].msg_len==3);CHECK(outgoing[3].msg_len==0x55555555);
    struct pollfd ready={receiver,POLLIN,0};CHECK(poll(&ready,1,1000)==1);
    CHECK(recvmmsg(receiver,incoming,4,MSG_DONTWAIT,0)==3&&errno==77);
    for(int i=0;i<3;++i)CHECK(incoming[i].msg_len==3&&!memcmp(received[i],payload[i],3));CHECK(incoming[3].msg_len==0x55555555);
    errno=0;CHECK(recvmmsg(receiver,incoming,4,MSG_DONTWAIT,0)==-1&&errno==EAGAIN);
    errno=77;CHECK(recvmmsg(receiver,incoming,0,0,0)==0&&sendmmsg(sender,outgoing,0,0)==0&&errno==77);
    struct timespec timeout={0,40000000};long long before=tick();
    CHECK(recvmmsg(receiver,incoming,4,0,&timeout)==0&&errno==77);
    long long elapsed=tick()-before;CHECK(elapsed>=20000000&&elapsed<2000000000LL&&timeout.tv_sec==0&&timeout.tv_nsec==0);
    timeout=(struct timespec){0,1000000000};CHECK(recvmmsg(receiver,incoming,4,0,&timeout)==-1&&errno==EINVAL);
    outgoing[3].msg_hdr.msg_iovlen=1;CHECK(sendmmsg(sender,outgoing,2,0)==2);CHECK(poll(&ready,1,1000)==1);
    timeout=(struct timespec){0,0};errno=77;CHECK(recvmmsg(receiver,incoming,4,0,&timeout)==1&&errno==77);
    CHECK(recvmmsg(receiver,incoming,4,MSG_DONTWAIT,0)==1&&errno==77);
    int descriptor_flags=fcntl(receiver,F_GETFL);CHECK(descriptor_flags>=0&&!fcntl(receiver,F_SETFL,descriptor_flags|O_NONBLOCK));
    timeout=(struct timespec){1,0};before=tick();CHECK(recvmmsg(receiver,incoming,4,0,&timeout)==-1&&errno==EAGAIN&&tick()-before<500000000);
    CHECK(!fcntl(receiver,F_SETFL,descriptor_flags));
    struct Delivery delivery={sender,outgoing[0].msg_hdr,-1};pthread_t thread;CHECK(!pthread_create(&thread,0,deliver,&delivery));
    timeout=(struct timespec){1,0};before=tick();CHECK(recvmmsg(receiver,incoming,4,MSG_WAITFORONE,&timeout)==1);
    CHECK(tick()-before<500000000&&timeout.tv_sec==0&&timeout.tv_nsec>0);CHECK(!pthread_join(thread,0)&&delivery.result==3);
    for(int consumer=0;consumer<5;++consumer){
        CHECK(sendmmsg(sender,outgoing,2,0)==2);CHECK(poll(&ready,1,1000)==1);incoming[1].msg_hdr.msg_iovlen=1025;
        incoming[1].msg_len=0x55555555;errno=77;CHECK(recvmmsg(receiver,incoming,2,MSG_DONTWAIT,0)==1&&errno==77&&incoming[1].msg_len==0x55555555);
        if(consumer==0){int pending=0;n=4;CHECK(!getsockopt(receiver,SOL_SOCKET,SO_ERROR,&pending,&n)&&pending==EMSGSIZE);}
        else if(consumer==1)CHECK(recvmsg(receiver,&incoming[0].msg_hdr,MSG_DONTWAIT)==-1&&errno==EMSGSIZE);
        else if(consumer==2)CHECK(recvfrom(receiver,received[0],4,MSG_DONTWAIT,0,0)==-1&&errno==EMSGSIZE);
        else if(consumer==3)CHECK(recvmmsg(receiver,incoming,0,0,0)==-1&&errno==EMSGSIZE);
        else CHECK(read(receiver,received[0],4)==-1&&errno==EMSGSIZE);
        CHECK(recvmsg(receiver,&incoming[0].msg_hdr,MSG_DONTWAIT)==3&&!memcmp(received[0],payload[1],3));incoming[1].msg_hdr.msg_iovlen=1;
        int pending=77;n=4;CHECK(!getsockopt(receiver,SOL_SOCKET,SO_ERROR,&pending,&n)&&pending==0);
    }
    CHECK(cordial_probe_message_waiters!=0);struct Waiting waiting={receiver,-1,0,0},other={receiver,-1,0,0};pthread_t second;CHECK(!pthread_create(&thread,0,wait_error,&waiting)&&!pthread_create(&second,0,wait_error,&other));
    before=tick();while(cordial_probe_message_waiters(receiver)<2&&tick()-before<1000000000LL){struct timespec pause={0,1000000};nanosleep(&pause,0);}
    CHECK(cordial_probe_message_waiters(receiver)==2);struct timespec settle={0,20000000};nanosleep(&settle,0);
    CHECK(sendmmsg(sender,outgoing,2,0)==2);incoming[1].msg_hdr.msg_iovlen=1025;
    CHECK(recvmmsg(receiver,incoming,2,MSG_DONTWAIT,0)==1);
    CHECK(!pthread_join(thread,0)&&waiting.result==1&&(waiting.events&POLLERR)&&waiting.elapsed<300000000);
    CHECK(!pthread_join(second,0)&&other.result==1&&(other.events&POLLERR)&&other.elapsed<300000000);
    int pending=0;n=4;CHECK(!getsockopt(receiver,SOL_SOCKET,SO_ERROR,&pending,&n)&&pending==EMSGSIZE);
    CHECK(recvmsg(receiver,&incoming[0].msg_hdr,MSG_DONTWAIT)==3);incoming[1].msg_hdr.msg_iovlen=1;
    CHECK(sendmmsg(sender,outgoing,1,0)==1);CHECK(poll(&ready,1,1000)==1);
    incoming[1].msg_hdr.msg_iovlen=1025;CHECK(recvmmsg(receiver,incoming,2,MSG_DONTWAIT,0)==1);incoming[1].msg_hdr.msg_iovlen=1;
    // The sole real packet was consumed; only the deferred receive error remains.
    struct Waiting selected={receiver,-1,0,0};CHECK(!pthread_create(&thread,0,select_error,&selected));
    CHECK(!pthread_join(thread,0)&&selected.result==1&&selected.events&&selected.elapsed<300000000);
    pending=0;n=4;CHECK(!getsockopt(receiver,SOL_SOCKET,SO_ERROR,&pending,&n)&&pending==EMSGSIZE);
    CHECK(recvmsg(receiver,&incoming[0].msg_hdr,MSG_DONTWAIT)==-1&&errno==EAGAIN);
    CHECK(sendmmsg(sender,outgoing,2,0)==2);CHECK(poll(&ready,1,1000)==1);incoming[1].msg_hdr.msg_iovlen=1025;
    CHECK(recvmmsg(receiver,incoming,2,MSG_DONTWAIT,0)==1);CHECK(!close(receiver));
    receiver=socket(family,SOCK_DGRAM,0);CHECK(receiver>=0);errno=0;CHECK(recvmsg(receiver,&incoming[0].msg_hdr,MSG_DONTWAIT)==-1&&errno==EAGAIN);
    CHECK(!close(receiver)&&!close(sender));return 0;
}
int cordial_messages_test(void){
    _Static_assert(sizeof(struct msghdr)==56&&offsetof(struct msghdr,msg_flags)==48,"Android message ABI");
    struct mmsghdr unused={0};struct msghdr empty={0};errno=0;CHECK(sendmsg(-1,&empty,0)==-1&&errno==EBADF);
    errno=0;CHECK(recvmsg(-1,&empty,MSG_DONTWAIT)==-1&&errno==EBADF);
    int directory=open(".",O_RDONLY);CHECK(directory>=0);
    CHECK(sendmsg(directory,&empty,0)==-1&&errno==ENOTSOCK);CHECK(recvmsg(directory,&empty,0)==-1&&errno==ENOTSOCK);
    CHECK(sendmmsg(directory,&unused,0,0)==-1&&errno==ENOTSOCK);CHECK(recvmmsg(directory,&unused,0,0,0)==-1&&errno==ENOTSOCK);CHECK(!close(directory));
    errno=0;CHECK(sendmmsg(-1,&unused,0,0)==-1&&errno==EBADF);CHECK(recvmmsg(-1,&unused,0,0,0)==-1&&errno==EBADF);
    int result=exercise(AF_INET);if(result)return result;result=exercise(AF_INET6);if(result)return result;
    result=batches(AF_INET);if(result)return result;return batches(AF_INET6);
}
