#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
extern int cordial_probe_socket_address(int,int,const void*,uint32_t,int) __attribute__((weak));
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_socket_error_readback[2];
union Address {struct sockaddr base;struct sockaddr_in v4;struct sockaddr_in6 v6;unsigned char bytes[128];};
static ssize_t receive(int fd,void* data,size_t count,int flags,void* address,socklen_t* length){
    for(int i=0;i<5000;++i){errno=77;ssize_t n=recvfrom(fd,data,count,flags|MSG_DONTWAIT,address,length);
        if(n>=0||errno!=EAGAIN)return n;struct timespec t={0,1000000};nanosleep(&t,0);}
    return -2;
}
static int exercise(int family){
    union Address a={0},b={0};socklen_t size=family==AF_INET?16:28;
    a.base.sa_family=b.base.sa_family=family;
    if(family==AF_INET){const unsigned char ip[]={127,0,0,1};memcpy(&a.v4.sin_addr,ip,4);memcpy(&b.v4.sin_addr,ip,4);}
    else{a.v6.sin6_addr.s6_addr[15]=b.v6.sin6_addr.s6_addr[15]=1;}
    errno=77;int left=socket(family,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);CHECK(left>=0&&errno==77);
    CHECK((fcntl(left,F_GETFL)&O_NONBLOCK)!=0&&(fcntl(left,F_GETFD)&FD_CLOEXEC)!=0);
    int right=socket(family,SOCK_DGRAM|SOCK_CLOEXEC,0);CHECK(right>=0&&(fcntl(right,F_GETFL)&O_NONBLOCK)==0);
    CHECK(bind(left,&a.base,size-1)==-1&&errno==EINVAL);
    CHECK(bind(left,&a.base,129)==-1&&errno==EINVAL);errno=77;
    CHECK(!bind(left,&a.base,size)&&errno==77);socklen_t length=sizeof(a);
    CHECK(!getsockname(left,&a.base,&length)&&length==size&&a.base.sa_family==family);
    CHECK(a.v4.sin_port!=0&&cordial_probe_socket_address(left,family,&a,size,0)==0);
    int (*get_name)(int,struct sockaddr*,socklen_t*)=getsockname;
    length=0;CHECK(!get_name(left,0,&length)&&length==size);
    length=1;CHECK(get_name(left,0,&length)==-1&&errno==EFAULT&&length==1);
    CHECK(bind(right,&a.base,size)==-1&&errno==EADDRINUSE);
    CHECK(!bind(right,&b.base,size));length=sizeof(b);CHECK(!getsockname(right,&b.base,&length)&&length==size);
    CHECK(cordial_probe_socket_address(right,family,&b,size,0)==0);
    for(unsigned n=0;n<=size;++n){unsigned char guarded[132];memset(guarded,0xa5,sizeof(guarded));length=n;
        CHECK(!getsockname(left,(struct sockaddr*)(guarded+1),&length)&&length==size);
        CHECK(guarded[0]==0xa5&&!memcmp(guarded+1,&a,n));
        for(unsigned i=n+1;i<sizeof(guarded);++i)CHECK(guarded[i]==0xa5);
    }
    union Address peer;memset(&peer,0xa5,sizeof(peer));length=sizeof(peer);
    CHECK(getpeername(left,&peer.base,&length)==-1&&errno==ENOTCONN&&length==sizeof(peer)&&peer.bytes[0]==0xa5);
    CHECK(!connect(left,&b.base,size));length=sizeof(peer);
    CHECK(!getpeername(left,&peer.base,&length)&&length==size&&!memcmp(&peer,&b,size));
    CHECK(cordial_probe_socket_address(left,family,&peer,size,1)==0);
    unsigned char packet[32];for(int i=0;i<32;++i)packet[i]=(unsigned char)(i*17);
    struct {unsigned char before;unsigned char data[32];unsigned char after;} received;
    memset(&received,0xa5,sizeof(received));memset(&peer,0xa5,sizeof(peer));length=sizeof(peer);
    CHECK(recvfrom(right,received.data,32,MSG_DONTWAIT,&peer.base,&length)==-1&&errno==EAGAIN&&length==sizeof(peer)&&peer.bytes[0]==0xa5);
    CHECK((fcntl(right,F_GETFL)&O_NONBLOCK)==0);
    errno=77;CHECK(sendto(left,packet,32,MSG_NOSIGNAL,0,0)==32&&errno==77);
    CHECK(receive(right,received.data,32,MSG_PEEK,&peer,&length)==32&&errno==77);
    CHECK(length==size&&!memcmp(&peer,&a,size)&&!memcmp(received.data,packet,32));
    length=sizeof(peer);CHECK(receive(right,received.data,32,0,&peer,&length)==32);
    CHECK(length==size&&!memcmp(&peer,&a,size)&&received.before==0xa5&&received.after==0xa5&&!memcmp(received.data,packet,32));
    CHECK(sendto(right,packet,32,0,&a.base,size)==32);
    CHECK(receive(left,received.data,32,0,0,0)==32&&!memcmp(received.data,packet,32));
    CHECK(sendto(left,packet,0,0,0,0)==0);memset(&peer,0xa5,sizeof(peer));length=sizeof(peer);
    CHECK(receive(right,received.data,32,0,&peer,&length)==0&&length==size&&!memcmp(&peer,&a,size));
    int value=1;CHECK(!setsockopt(left,SOL_SOCKET,SO_REUSEADDR,&value,4));
    value=0;length=4;CHECK(!getsockopt(left,SOL_SOCKET,SO_REUSEADDR,&value,&length)&&length==4&&value==1);
    for(unsigned n=0;n<=5;++n){unsigned char guarded[8];memset(guarded,0xa5,sizeof(guarded));length=n;
        CHECK(!getsockopt(left,SOL_SOCKET,SO_TYPE,guarded+1,&length)&&length==(n<4?n:4));
        int type=SOCK_DGRAM;CHECK(guarded[0]==0xa5&&!memcmp(guarded+1,&type,length));
        for(unsigned i=length+1;i<8;++i)CHECK(guarded[i]==0xa5);
    }
    length=0;CHECK(!getsockopt(left,SOL_SOCKET,SO_TYPE,0,&length)&&length==0);
    value=1234;length=4;CHECK(getsockopt(left,SOL_SOCKET,0x7fffffff,&value,&length)==-1&&errno==ENOPROTOOPT&&value==1234&&length==4);
    CHECK(!close(right));
    int refused=0;
    for(int i=0;i<100&&!refused;++i){
        ssize_t sent=sendto(left,packet,1,0,0,0);CHECK(sent==1||(sent==-1&&errno==ECONNREFUSED));
        value=0;length=4;CHECK(!getsockopt(left,SOL_SOCKET,SO_ERROR,&value,&length)&&length==4);
        if(value)cordial_socket_error_readback[family==AF_INET6]=value;
        CHECK(value==0||value==ECONNREFUSED);refused=value==ECONNREFUSED;
        if(!refused){struct timespec t={0,1000000};nanosleep(&t,0);}
    }
    CHECK(refused);value=-1;length=4;CHECK(!getsockopt(left,SOL_SOCKET,SO_ERROR,&value,&length)&&value==0);
    CHECK(!close(left));
    int stream=socket(family,SOCK_STREAM,0);CHECK(stream>=0);value=1;
    CHECK(!setsockopt(stream,IPPROTO_TCP,TCP_NODELAY,&value,4));value=0;length=4;
    CHECK(!getsockopt(stream,IPPROTO_TCP,TCP_NODELAY,&value,&length)&&length==4&&value==1);
    CHECK(!close(stream));return 0;
}
int cordial_sockets_test(void){
    CHECK(cordial_probe_socket_address!=0);
    errno=0;CHECK(sendto(-1,"x",1,0,0,0)==-1&&errno==EBADF);
    errno=0;CHECK(socket(AF_UNIX,SOCK_DGRAM,0)==-1&&errno==EAFNOSUPPORT);
    union Address a;memset(&a,0xa5,sizeof(a));socklen_t n=sizeof(a);
    CHECK(getsockname(-1,&a.base,&n)==-1&&errno==EBADF&&n==sizeof(a)&&a.bytes[0]==0xa5);
    int rc=exercise(AF_INET);if(rc)return rc;return exercise(AF_INET6);
}
