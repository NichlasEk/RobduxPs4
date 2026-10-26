#include <poll.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <time.h>
extern int cordial_poll_shutdown(int) __attribute__((weak));
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(fd_set)==128&&sizeof(fd_mask)==8,"Android x86-64 descriptor set");
int cordial_fdset_test(void){
    struct {uint64_t before;fd_set bits;uint64_t after;} storage={0x123456789abcdef0ULL,{0},0xfedcba9876543210ULL};
    unsigned char expected[128]={0};errno=77;
    for(int fd=0;fd<1024;++fd){
        CHECK(!__FD_ISSET_chk(fd,&storage.bits,sizeof(storage.bits)));
        FD_SET(fd,&storage.bits);expected[fd/8]|=(unsigned char)(1u<<(fd%8));
        CHECK(FD_ISSET(fd,&storage.bits)==1&&__FD_ISSET(fd,&storage.bits)==1);
        CHECK(!memcmp(&storage.bits,expected,sizeof(expected))&&errno==77);
        __FD_SET_chk(fd,&storage.bits,(size_t)-1);CHECK(!memcmp(&storage.bits,expected,sizeof(expected)));
    }
    for(int fd=1023;fd>=0;--fd){
        FD_CLR(fd,&storage.bits);expected[fd/8]&=(unsigned char)~(1u<<(fd%8));
        CHECK(FD_ISSET(fd,&storage.bits)==0&&__FD_ISSET(fd,&storage.bits)==0);
        CHECK(!memcmp(&storage.bits,expected,sizeof(expected))&&errno==77);
        __FD_CLR_chk(fd,&storage.bits,256);CHECK(!memcmp(&storage.bits,expected,sizeof(expected)));
    }
    CHECK(storage.before==0x123456789abcdef0ULL&&storage.after==0xfedcba9876543210ULL&&errno==77);
    return 0;
}
int cordial_fdset_fatal(int which){
    fd_set set;FD_ZERO(&set);int fd=which%3==0?-1:which%3==1?1024:0;
    size_t capacity=which%3==2?127:sizeof(set);
    if(which/3==0)__FD_SET_chk(fd,&set,capacity);
    else if(which/3==1)__FD_CLR_chk(fd,&set,capacity);
    else return __FD_ISSET_chk(fd,&set,capacity);
    return 101;
}
static double ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec/1000000.0;}
static void* writer(void* p){struct timespec t={0,50000000};nanosleep(&t,0);return write((int)(intptr_t)p,"wake",4)==4?0:(void*)1;}
static int datagram(int family){
    int left=socket(family,SOCK_DGRAM,0),right=socket(family,SOCK_DGRAM,0);CHECK(left>=0&&right>=0);
    union {struct sockaddr a;struct sockaddr_in v4;struct sockaddr_in6 v6;} address={0};
    address.a.sa_family=family;socklen_t size=family==AF_INET?16:28;
    if(family==AF_INET){const unsigned char ip[]={127,0,0,1};memcpy(&address.v4.sin_addr,ip,4);}else address.v6.sin6_addr.s6_addr[15]=1;
    CHECK(!bind(right,&address.a,size)&&!getsockname(right,&address.a,&size));
    struct pollfd f={right,POLLIN|POLLRDNORM,99};CHECK(!poll(&f,1,0)&&!f.revents);
    CHECK(sendto(left,"abc",3,0,&address.a,size)==3);CHECK(poll(&f,1,1000)==1&&f.revents==(POLLIN|POLLRDNORM));
    char data[4];CHECK(recvfrom(right,data,4,0,0,0)==3&&!memcmp(data,"abc",3));CHECK(!poll(&f,1,0)&&!f.revents);
    CHECK(sendto(left,"",0,0,&address.a,size)==0);CHECK(poll(&f,1,1000)==1&&f.revents==(POLLIN|POLLRDNORM));
    CHECK(recvfrom(right,data,4,0,0,0)==0);CHECK(!poll(&f,1,0)&&!f.revents);
    CHECK(!close(left)&&!close(right));return 0;
}
int cordial_select_test(int readfd,int writefd,int stream,int peer,int ordinary){
    _Static_assert(sizeof(struct timeval)==16,"Android timeval ABI");
    int maxfd=readfd; if(writefd>maxfd)maxfd=writefd;if(stream>maxfd)maxfd=stream;
    struct {uint64_t before;fd_set r,w,e;uint64_t after;} sets;
    memset(&sets,0,sizeof(sets));sets.before=0x123456789abcdef0ULL;sets.after=0xfedcba9876543210ULL;
    FD_SET(readfd,&sets.r);FD_SET(writefd,&sets.w);FD_SET(stream,&sets.e);
    struct timeval timeout={0,0};errno=77;
    CHECK(select(maxfd+1,&sets.r,&sets.w,&sets.e,&timeout)==1&&errno==77);
    CHECK(!FD_ISSET(readfd,&sets.r)&&FD_ISSET(writefd,&sets.w)&&!FD_ISSET(stream,&sets.e));
    CHECK(!timeout.tv_sec&&!timeout.tv_usec);
    CHECK(sendto(peer,"sel",3,0,0,0)==3);
    FD_ZERO(&sets.r);FD_ZERO(&sets.w);FD_SET(stream,&sets.r);FD_SET(stream,&sets.w);FD_SET(writefd,&sets.w);
    timeout=(struct timeval){1,0};errno=77;
    CHECK(select(maxfd+1,&sets.r,&sets.w,0,&timeout)==3&&errno==77);
    CHECK(FD_ISSET(stream,&sets.r)&&FD_ISSET(stream,&sets.w)&&FD_ISSET(writefd,&sets.w));
    CHECK(timeout.tv_sec==0&&timeout.tv_usec>0&&timeout.tv_usec<=1000000);
    char data[8];CHECK(read(stream,data,3)==3&&!memcmp(data,"sel",3));
    FD_ZERO(&sets.r);FD_SET(readfd,&sets.r);timeout=(struct timeval){0,20000};double start=ms();
    CHECK(!select(readfd+1,&sets.r,0,0,&timeout)&&!FD_ISSET(readfd,&sets.r));
    CHECK(ms()-start>=10&&ms()-start<3000&&!timeout.tv_sec&&!timeout.tv_usec);
    timeout=(struct timeval){0,20000};start=ms();CHECK(!select(0,0,0,0,&timeout)&&ms()-start>=10);
    pthread_t thread;CHECK(!pthread_create(&thread,0,writer,(void*)(intptr_t)writefd));
    FD_ZERO(&sets.r);FD_SET(readfd,&sets.r);errno=77;
    CHECK(select(readfd+1,&sets.r,0,0,0)==1&&FD_ISSET(readfd,&sets.r)&&errno==77);
    void* result=(void*)1;CHECK(!pthread_join(thread,&result)&&!result);
    CHECK(read(readfd,data,4)==4&&!memcmp(data,"wake",4));
    FD_ZERO(&sets.e);FD_SET(stream,&sets.e);timeout=(struct timeval){0,20000};start=ms();
    CHECK(!select(stream+1,0,0,&sets.e,&timeout)&&!FD_ISSET(stream,&sets.e)&&ms()-start>=10);
    CHECK(sendto(peer,"!",1,MSG_OOB,0,0)==1);FD_SET(stream,&sets.e);timeout=(struct timeval){1,0};
    CHECK(select(stream+1,0,0,&sets.e,&timeout)==1&&FD_ISSET(stream,&sets.e));
    CHECK(recvfrom(stream,data,1,MSG_OOB,0,0)==1&&data[0]=='!');
    int dead=socket(AF_INET,SOCK_DGRAM,0);CHECK(dead>=0&&dead<1024&&!close(dead));
    FD_ZERO(&sets.r);FD_SET(dead,&sets.r);fd_set original=sets.r;timeout=(struct timeval){1,0};errno=77;
    CHECK(select(dead+1,&sets.r,0,0,&timeout)==-1&&errno==EBADF&&!memcmp(&sets.r,&original,sizeof(original)));
    timeout=(struct timeval){0,0};errno=77;CHECK(select(-1,0,0,0,&timeout)==-1&&errno==EINVAL);
    timeout=(struct timeval){-1,0};errno=77;CHECK(select(0,0,0,0,&timeout)==-1&&errno==EINVAL&&timeout.tv_sec==-1);
    timeout=(struct timeval){0,-1};errno=77;CHECK(select(0,0,0,0,&timeout)==-1&&errno==EINVAL&&timeout.tv_usec==-1);
    FD_ZERO(&sets.w);FD_SET(writefd,&sets.w);timeout=(struct timeval){0,1000001};errno=77;
    CHECK(select(writefd+1,0,&sets.w,0,&timeout)==1&&errno==77&&timeout.tv_usec>=0&&timeout.tv_usec<1000000);
    memset(&sets.r,0xa5,sizeof(sets.r));original=sets.r;timeout=(struct timeval){0,0};
    CHECK(!select(0,&sets.r,0,0,&timeout)&&!memcmp(&sets.r,&original,sizeof(original)));
    FD_ZERO(&sets.r);FD_ZERO(&sets.w);FD_SET(ordinary,&sets.r);FD_SET(ordinary,&sets.w);timeout=(struct timeval){0,0};errno=77;
    CHECK(select(ordinary+1,&sets.r,&sets.w,0,&timeout)==2&&FD_ISSET(ordinary,&sets.r)&&FD_ISSET(ordinary,&sets.w)&&errno==77);
    struct {uint64_t before,bits[1024],after;} large={0x1234,{0},0x5678};
    large.bits[writefd/64]=1ULL<<(writefd%64);timeout=(struct timeval){0,0};
    CHECK(select(65535,0,(fd_set*)large.bits,0,&timeout)==1);
    for(unsigned i=0;i<1024;i++)CHECK(large.bits[i]==(i==(unsigned)writefd/64?(1ULL<<(writefd%64)):0));
    CHECK(large.before==0x1234&&large.after==0x5678);
    errno=77;CHECK(select(65536,0,(fd_set*)large.bits,0,&timeout)==-1&&errno==EINVAL);
    CHECK(sets.before==0x123456789abcdef0ULL&&sets.after==0xfedcba9876543210ULL);
    return 0;
}
int cordial_poll_test(int readfd,int writefd,int stream,int peer){
    _Static_assert(sizeof(nfds_t)==4&&sizeof(struct pollfd)==8,"NDK poll ABI");
    struct pollfd input[5]={{readfd,POLLRDNORM,99},{writefd,POLLWRNORM,99},{writefd,POLLOUT|POLLWRNORM,99},{-1,-1,99},{INT_MAX,0,99}};
    unsigned char guarded[sizeof(input)+2];memset(guarded,0xa5,sizeof(guarded));memcpy(guarded+1,input,sizeof(input));
    errno=77;CHECK(poll((struct pollfd*)(guarded+1),5,1000)==3&&errno==77);
    CHECK(guarded[0]==0xa5&&guarded[sizeof(guarded)-1]==0xa5);
    struct pollfd result[5];memcpy(result,guarded+1,sizeof(result));
    const short expected[]={0,POLLWRNORM,POLLOUT|POLLWRNORM,0,POLLNVAL};
    for(int i=0;i<5;++i)CHECK(result[i].fd==input[i].fd&&result[i].events==input[i].events&&result[i].revents==expected[i]);
    struct pollfd f={readfd,POLLIN|POLLRDNORM,99};double start=ms();
    CHECK(poll(&f,1,40)==0&&!f.revents);CHECK(ms()-start>=20&&ms()-start<3000);
    CHECK(write(writefd,"abc",3)==3);CHECK(poll(&f,1,0)==1&&f.revents==(POLLIN|POLLRDNORM));
    char data[16];CHECK(read(readfd,data,2)==2&&!memcmp(data,"ab",2));CHECK(poll(&f,1,0)==1);
    CHECK(read(readfd,data,1)==1&&data[0]=='c');CHECK(!poll(&f,1,0)&&!f.revents);
    pthread_t thread;CHECK(!pthread_create(&thread,0,writer,(void*)(intptr_t)writefd));start=ms();
    CHECK(poll(&f,1,-2)==1&&f.revents==(POLLIN|POLLRDNORM));CHECK(ms()-start>=20&&ms()-start<3000);
    void* returned=(void*)1;CHECK(!pthread_join(thread,&returned)&&!returned);
    CHECK(read(readfd,data,4)==4&&!memcmp(data,"wake",4));
    start=ms();CHECK(!poll(0,0,40)&&ms()-start>=20);
    f.events=POLLRDHUP;f.revents=1234;CHECK(poll(&f,1,0)==-1&&errno==ENOTSUP&&f.revents==1234);
    CHECK(poll((struct pollfd*)0,1,0)==-1&&errno==EFAULT);
    CHECK(poll(&f,65536,0)==-1&&errno==EINVAL&&f.revents==1234);
    static struct pollfd boundary[65535];
    for(unsigned i=0;i<65535;++i)boundary[i]=(struct pollfd){-1,0,1234};
    CHECK(!poll(boundary,65535,0));for(unsigned i=0;i<65535;++i)CHECK(!boundary[i].revents);
    f.fd=-1;f.events=-1;CHECK(!poll(&f,1,0)&&!f.revents);
    f.fd=stream;f.events=POLLIN|POLLRDNORM;CHECK(!poll(&f,1,0));
    CHECK(sendto(peer,"tcp",3,0,0,0)==3);CHECK(poll(&f,1,1000)==1&&f.revents==(POLLIN|POLLRDNORM));
    CHECK(recvfrom(stream,data,1,0,0,0)==1&&data[0]=='t');CHECK(poll(&f,1,0)==1);
    CHECK(recvfrom(stream,data,2,0,0,0)==2&&!memcmp(data,"cp",2));CHECK(!poll(&f,1,0));
    CHECK(cordial_poll_shutdown&&!cordial_poll_shutdown(peer));CHECK(poll(&f,1,1000)==1&&(f.revents&POLLIN));
    CHECK(recvfrom(stream,data,1,0,0,0)==0);
    CHECK(sendto(stream,"reply",5,0,0,0)==5);
    struct pollfd back={peer,POLLIN,0};CHECK(poll(&back,1,1000)==1&&(back.revents&POLLIN));
    CHECK(recvfrom(peer,data,5,0,0,0)==5&&!memcmp(data,"reply",5));
    int rc=datagram(AF_INET);if(rc)return rc;rc=datagram(AF_INET6);if(rc)return rc;
    CHECK(!close(writefd));f.fd=readfd;f.events=0;CHECK(poll(&f,1,1000)==1&&f.revents==POLLHUP);
    CHECK(read(readfd,data,1)==0);CHECK(!close(readfd));f.revents=0;start=ms();
    CHECK(poll(&f,1,1000)==1&&f.revents==POLLNVAL&&ms()-start<500);
    return 0;
}
