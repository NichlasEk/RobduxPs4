#include <sys/socket.h>
#include <sys/uio.h>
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
    char data[32];CHECK(recvfrom(pair.fd[0],data,sizeof(data),MSG_DONTWAIT,0,0)==-1&&errno==EAGAIN);
    CHECK(sendto(pair.fd[0],"abcde",5,MSG_NOSIGNAL,0,0)==5);CHECK(ready(pair.fd[1]));
    CHECK(recvfrom(pair.fd[1],data,2,MSG_PEEK,0,0)==2&&!memcmp(data,"ab",2));
    CHECK(recvfrom(pair.fd[1],data,2,0,0,0)==2&&!memcmp(data,"ab",2));
    if(type==SOCK_STREAM){CHECK(read(pair.fd[1],data,3)==3&&!memcmp(data,"cde",3));}
    else{CHECK(recvfrom(pair.fd[1],data,sizeof(data),MSG_DONTWAIT,0,0)==-1&&errno==EAGAIN);}
    CHECK(write(pair.fd[1],"back",4)==4);CHECK(ready(pair.fd[0]));CHECK(read(pair.fd[0],data,sizeof(data))==4&&!memcmp(data,"back",4));
    struct iovec sendv[2]={{"two",3},{"parts",5}};struct msghdr send={0};send.msg_iov=sendv;send.msg_iovlen=2;
    CHECK(sendmsg(pair.fd[0],&send,MSG_NOSIGNAL)==8);CHECK(ready(pair.fd[1]));
    char a[3],b[5];struct iovec recvv[2]={{a,3},{b,5}};struct msghdr receive={0};receive.msg_iov=recvv;receive.msg_iovlen=2;
    CHECK(recvmsg(pair.fd[1],&receive,0)==8&&!memcmp(a,"two",3)&&!memcmp(b,"parts",5)&&receive.msg_controllen==0);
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
