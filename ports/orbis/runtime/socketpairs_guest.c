#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <string.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_socketpairs_cases;
static int ready(int fd){struct pollfd p={fd,POLLIN,0};return poll(&p,1,1000)==1&&(p.revents&POLLIN);}
static int one(int kind,int flags){
    struct {unsigned before;int fd[2];unsigned after;} pair={0xa5a5a5a5,{-123,-456},0x5a5a5a5a};
    errno=77;CHECK(!socketpair(AF_UNIX,kind|flags,0,pair.fd)&&errno==77);
    CHECK(pair.before==0xa5a5a5a5&&pair.after==0x5a5a5a5a&&pair.fd[0]>=0&&pair.fd[1]>=0&&pair.fd[0]!=pair.fd[1]);
    int type=kind==SOCK_RAW?SOCK_DGRAM:kind;
    for(int i=0;i<2;++i){
        CHECK(!!(fcntl(pair.fd[i],F_GETFL)&O_NONBLOCK)==!!(flags&SOCK_NONBLOCK));
        CHECK(!!(fcntl(pair.fd[i],F_GETFD)&FD_CLOEXEC)==!!(flags&SOCK_CLOEXEC));
        int actual=-1;socklen_t size=sizeof(actual);CHECK(!getsockopt(pair.fd[i],SOL_SOCKET,SO_TYPE,&actual,&size)&&size==sizeof(actual)&&actual==type);
        actual=-1;size=sizeof(actual);CHECK(!getsockopt(pair.fd[i],SOL_SOCKET,SO_ERROR,&actual,&size)&&actual==0);
    }
    for(int peer=0;peer<2;++peer)for(unsigned cap=0;cap<4;++cap){
        unsigned char address[6];memset(address,0xa5,sizeof(address));socklen_t length=cap;
        CHECK(!(peer?getpeername(pair.fd[0],(struct sockaddr*)(address+1),&length):getsockname(pair.fd[0],(struct sockaddr*)(address+1),&length))&&length==2);
        CHECK(address[0]==0xa5&&address[5]==0xa5);
        if(cap)CHECK(address[1]==AF_UNIX);else CHECK(address[1]==0xa5);
        if(cap>1)CHECK(address[2]==0);else CHECK(address[2]==0xa5);
        CHECK(address[3]==0xa5&&address[4]==0xa5);
    }
    int buffer=4096;CHECK(!setsockopt(pair.fd[0],SOL_SOCKET,SO_SNDBUF,&buffer,sizeof(buffer)));
    buffer=0;socklen_t size=sizeof(buffer);CHECK(!getsockopt(pair.fd[0],SOL_SOCKET,SO_SNDBUF,&buffer,&size)&&buffer>=4096);
    char data[32];CHECK(recvfrom(pair.fd[0],data,sizeof(data),MSG_DONTWAIT,0,0)==-1&&errno==EAGAIN);
    CHECK(sendto(pair.fd[0],"abcde",5,MSG_NOSIGNAL,0,0)==5);CHECK(ready(pair.fd[1]));
    CHECK(recvfrom(pair.fd[1],data,2,MSG_PEEK,0,0)==2&&!memcmp(data,"ab",2));
    CHECK(recvfrom(pair.fd[1],data,2,0,0,0)==2&&!memcmp(data,"ab",2));
    if(type==SOCK_STREAM){CHECK(read(pair.fd[1],data,3)==3&&!memcmp(data,"cde",3));}
    else{CHECK(recvfrom(pair.fd[1],data,sizeof(data),MSG_DONTWAIT,0,0)==-1&&errno==EAGAIN);}
    CHECK(write(pair.fd[1],"back",4)==4);CHECK(ready(pair.fd[0]));CHECK(read(pair.fd[0],data,sizeof(data))==4&&!memcmp(data,"back",4));
    CHECK(write(pair.fd[0],"source",6)==6);CHECK(ready(pair.fd[1]));
    unsigned char source[16];memset(source,0xa5,sizeof(source));socklen_t source_size=sizeof(source);
    CHECK(recvfrom(pair.fd[1],data,sizeof(data),0,(struct sockaddr*)source,&source_size)==6&&!memcmp(data,"source",6)&&source_size==0);
    for(unsigned i=0;i<sizeof(source);++i)CHECK(source[i]==0xa5);
    struct iovec sendv[2]={{"two",3},{"parts",5}};struct msghdr send={0};send.msg_iov=sendv;send.msg_iovlen=2;
    CHECK(sendmsg(pair.fd[0],&send,MSG_NOSIGNAL)==8);CHECK(ready(pair.fd[1]));
    char a[3],b[5];struct iovec recvv[2]={{a,3},{b,5}};struct msghdr receive={0};receive.msg_iov=recvv;receive.msg_iovlen=2;
    CHECK(recvmsg(pair.fd[1],&receive,0)==8&&!memcmp(a,"two",3)&&!memcmp(b,"parts",5)&&receive.msg_controllen==0);
    if(type==SOCK_DGRAM){
        int enabled=1;CHECK(!setsockopt(pair.fd[1],SOL_SOCKET,SO_TIMESTAMP,&enabled,sizeof(enabled)));
        CHECK(sendto(pair.fd[0],"stamp",5,0,0,0)==5);CHECK(ready(pair.fd[1]));
        union {struct cmsghdr alignment;unsigned char bytes[128];} control;
        struct iovec vector={data,sizeof(data)};struct msghdr stamped={0};stamped.msg_iov=&vector;stamped.msg_iovlen=1;stamped.msg_control=control.bytes;stamped.msg_controllen=sizeof(control.bytes);
        CHECK(recvmsg(pair.fd[1],&stamped,0)==5&&!memcmp(data,"stamp",5));
        struct cmsghdr* c=CMSG_FIRSTHDR(&stamped);CHECK(c&&c->cmsg_level==SOL_SOCKET&&c->cmsg_type==SCM_TIMESTAMP&&c->cmsg_len==CMSG_LEN(sizeof(struct timeval)));
        struct timeval stamp;memcpy(&stamp,CMSG_DATA(c),sizeof(stamp));CHECK(stamp.tv_sec>0&&stamp.tv_usec>=0&&stamp.tv_usec<1000000);
        enabled=0;CHECK(!setsockopt(pair.fd[1],SOL_SOCKET,SO_TIMESTAMP,&enabled,sizeof(enabled)));
    }
    if(type!=SOCK_STREAM){
        CHECK(sendto(pair.fd[0],"first",5,0,0,0)==5&&sendto(pair.fd[0],"second!",7,0,0,0)==7);
        CHECK(ready(pair.fd[1]));CHECK(read(pair.fd[1],data,sizeof(data))==5&&!memcmp(data,"first",5));
        CHECK(read(pair.fd[1],data,sizeof(data))==7&&!memcmp(data,"second!",7));
        CHECK(sendto(pair.fd[0],data,0,0,0,0)==0);CHECK(ready(pair.fd[1]));CHECK(read(pair.fd[1],data,sizeof(data))==0);
        CHECK(sendto(pair.fd[0],"after",5,0,0,0)==5);CHECK(ready(pair.fd[1]));CHECK(read(pair.fd[1],data,sizeof(data))==5&&!memcmp(data,"after",5));
    }
    if(type==SOCK_STREAM||type==SOCK_SEQPACKET){
        CHECK(!shutdown(pair.fd[0],SHUT_WR));CHECK(ready(pair.fd[1]));CHECK(read(pair.fd[1],data,sizeof(data))==0);
        CHECK(sendto(pair.fd[0],"x",1,MSG_NOSIGNAL,0,0)==-1&&errno==EPIPE);
        CHECK(write(pair.fd[1],"open",4)==4);CHECK(ready(pair.fd[0]));CHECK(read(pair.fd[0],data,sizeof(data))==4&&!memcmp(data,"open",4));
    }
    CHECK(!close(pair.fd[0])&&!close(pair.fd[1]));++cordial_socketpairs_cases;return 0;
}
int cordial_socketpairs_test(void){
    int kinds[]={SOCK_STREAM,SOCK_DGRAM,SOCK_RAW,SOCK_SEQPACKET};
    for(unsigned i=0;i<4;++i)for(int flagged=0;flagged<2;++flagged){int rc=one(kinds[i],flagged?(SOCK_NONBLOCK|SOCK_CLOEXEC):0);if(rc)return rc;}
    const int invalid[][4]={{AF_INET,SOCK_STREAM,0,EOPNOTSUPP},{AF_INET6,SOCK_STREAM,0,EOPNOTSUPP},{0,SOCK_STREAM,0,EAFNOSUPPORT},{AF_UNIX,0,0,ESOCKTNOSUPPORT},{AF_UNIX,4,0,ESOCKTNOSUPPORT},{AF_UNIX,SOCK_STREAM,999,EPROTONOSUPPORT},{AF_UNIX,0x40000000,0,EINVAL}};
    for(unsigned i=0;i<sizeof(invalid)/sizeof(*invalid);++i){int fds[2]={-123,-456};CHECK(socketpair(invalid[i][0],invalid[i][1],invalid[i][2],fds)==-1&&errno==invalid[i][3]&&fds[0]==-123&&fds[1]==-456);}
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,(void*)0)==-1&&errno==EFAULT);
    int pair[2];CHECK(!socketpair(AF_UNIX,SOCK_STREAM,1,pair));CHECK(!close(pair[0])&&!close(pair[1]));
    return 0;
}
