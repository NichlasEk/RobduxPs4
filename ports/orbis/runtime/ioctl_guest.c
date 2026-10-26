#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static int flags(int fd){
    unsigned char guard[6]={0xa5,0,0,0,0,0xa5};int value=-7;memcpy(guard+1,&value,4);
    int before=fcntl(fd,F_GETFL);CHECK(before>=0);errno=77;
    CHECK(!ioctl(fd,FIONBIO,guard+1)&&errno==77);
    CHECK((fcntl(fd,F_GETFL)&O_NONBLOCK)&&!memcmp(guard+1,&value,4));
    value=0;memcpy(guard+1,&value,4);CHECK(!ioctl(fd,FIONBIO,guard+1));
    CHECK(fcntl(fd,F_GETFL)==(before&~O_NONBLOCK));
    CHECK(guard[0]==0xa5&&guard[5]==0xa5&&!memcmp(guard+1,&value,4));
    CHECK(!ioctl(fd,FIOCLEX)&&(fcntl(fd,F_GETFD)&FD_CLOEXEC));
    CHECK(!ioctl(fd,FIONCLEX)&&!(fcntl(fd,F_GETFD)&FD_CLOEXEC));
    CHECK(ioctl(fd,FIONBIO,(void*)0)==-1&&errno==EFAULT);
    CHECK(ioctl(fd,0xdeadbeef)==-1&&errno==ENOTTY);
    return 0;
}
static int pending(int fd,int expected){
    for(int i=0;i<1000;++i){
        unsigned char guard[6];memset(guard,0xa5,6);errno=77;
        CHECK(!ioctl(fd,FIONREAD,guard+1)&&errno==77&&guard[0]==0xa5&&guard[5]==0xa5);
        int count;memcpy(&count,guard+1,4);if(count==expected)return 0;
        struct timespec t={0,1000000};nanosleep(&t,0);
    }return __LINE__;
}
int cordial_ioctl_test(int readfd,int writefd,int stream,int peer){
    int rc=flags(readfd);if(rc)return rc;
    char data[16];int value=1;
    CHECK(!ioctl(readfd,FIONBIO,&value));CHECK(read(readfd,data,1)==-1&&errno==EAGAIN);
    value=0;CHECK(!ioctl(readfd,FIONBIO,&value));
    CHECK(write(writefd,"abcde",5)==5);rc=pending(readfd,5);if(rc)return rc;
    CHECK(read(readfd,data,2)==2&&!memcmp(data,"ab",2));rc=pending(readfd,3);if(rc)return rc;
    CHECK(read(readfd,data,3)==3&&!memcmp(data,"cde",3));rc=pending(readfd,0);if(rc)return rc;
    rc=flags(stream);if(rc)return rc;
    CHECK(sendto(peer,"hello world!",12,0,0,0)==12);rc=pending(stream,12);if(rc)return rc;
    CHECK(recvfrom(stream,data,3,0,0,0)==3&&!memcmp(data,"hel",3));rc=pending(stream,9);if(rc)return rc;
    CHECK(recvfrom(stream,data,9,0,0,0)==9&&!memcmp(data,"lo world!",9));rc=pending(stream,0);if(rc)return rc;
    for(int family=AF_INET;family<=AF_INET6;family+=AF_INET6-AF_INET){
        int udp=socket(family,SOCK_DGRAM,0);CHECK(udp>=0);rc=flags(udp);if(rc)return rc;
        value=0x12345678;CHECK(ioctl(udp,FIONREAD,&value)==-1&&errno==ENOTSUP&&value==0x12345678);
        CHECK(!close(udp));
    }
    value=1234;CHECK(ioctl(-1,FIONREAD,&value)==-1&&errno==EBADF&&value==1234);
    CHECK(ioctl(-1,FIONBIO,&value)==-1&&errno==EBADF&&value==1234);
    CHECK(ioctl(-1,FIOCLEX)==-1&&errno==EBADF);
    CHECK(ioctl(readfd,FIONREAD,(void*)0)==-1&&errno==EFAULT);
    return 0;
}
