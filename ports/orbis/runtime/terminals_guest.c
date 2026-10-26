#include <termios.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <poll.h>
#include <errno.h>
#include <string.h>
#include <stddef.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(struct termios)==36&&offsetof(struct termios,c_cc)==17,"Android termios ABI");
static int ready(int fd,int wait){struct pollfd p={fd,POLLIN,0};int rc=poll(&p,1,wait);return rc<0?-1:rc&&!!(p.revents&POLLIN);}
static int read_exact(int fd,const char* expected,int size){char data[32];CHECK(ready(fd,1000)==1);int n=read(fd,data,sizeof(data));CHECK(n==size&&!memcmp(data,expected,size));return 0;}
int cordial_terminals_test(int master,int slave,int file,int pipefd,int socketfd){
    struct {unsigned before;struct termios value;unsigned after;} guard;
    memset(&guard,0xa5,sizeof(guard));errno=77;
    CHECK(!tcgetattr(slave,&guard.value)&&errno==77&&guard.before==0xa5a5a5a5&&guard.after==0xa5a5a5a5);
    struct termios original=guard.value;
    int bad[]={-1,file,pipefd,socketfd};
    for(unsigned i=0;i<4;++i){
        memset(&guard.value,0xa5,sizeof(guard.value));struct termios saved=guard.value;
        CHECK(tcgetattr(bad[i],&guard.value)==-1&&errno==(i?ENOTTY:EBADF)&&!memcmp(&saved,&guard.value,sizeof(saved)));
        CHECK(tcsetattr(bad[i],TCSANOW,&original)==-1&&errno==(i?ENOTTY:EBADF));
    }
    CHECK(tcsetattr(slave,-1,&original)==-1&&errno==EINVAL);
    CHECK(tcsetattr(slave,3,&original)==-1&&errno==EINVAL);
    struct termios raw=original;raw.c_iflag=0;raw.c_oflag=0;raw.c_lflag=0;
    raw.c_cflag=(raw.c_cflag&~(CBAUD|CIBAUD|CSIZE))|B9600|CS8|CREAD;
    raw.c_cc[VMIN]=1;raw.c_cc[VTIME]=0;
    errno=77;CHECK(!tcsetattr(slave,TCSANOW,&raw)&&errno==77);
    struct termios actual;CHECK(!tcgetattr(slave,&actual));
    CHECK(actual.c_iflag==0&&actual.c_oflag==0&&actual.c_lflag==0&&(actual.c_cflag&CBAUD)==B9600&&actual.c_cc[VMIN]==1&&actual.c_cc[VTIME]==0);
    CHECK(write(master,"R\r\n",3)==3);int rc=read_exact(slave,"R\r\n",3);if(rc)return rc;
    CHECK(write(slave,"S\n",2)==2);rc=read_exact(master,"S\n",2);if(rc)return rc;
    raw.c_cflag=(raw.c_cflag&~CBAUD)|B115200;CHECK(!tcsetattr(slave,TCSADRAIN,&raw));
    CHECK(!tcgetattr(slave,&actual)&&(actual.c_cflag&CBAUD)==B115200);
    struct termios canonical=raw;canonical.c_lflag=ICANON;canonical.c_cc[VEOF]=4;
    CHECK(!tcsetattr(slave,TCSANOW,&canonical));CHECK(write(master,"x",1)==1);CHECK(ready(slave,30)==0);
    CHECK(write(master,"\n",1)==1);rc=read_exact(slave,"x\n",2);if(rc)return rc;
    CHECK(ready(master,30)==0);
    canonical.c_lflag|=ECHO;CHECK(!tcsetattr(slave,TCSANOW,&canonical));
    CHECK(write(master,"z\n",2)==2);rc=read_exact(master,"z\n",2);if(rc)return rc;rc=read_exact(slave,"z\n",2);if(rc)return rc;
    CHECK(!tcsetattr(slave,TCSANOW,&raw));CHECK(write(master,"drop",4)==4);CHECK(ready(slave,1000)==1);
    CHECK(!tcsetattr(slave,TCSAFLUSH,&raw));CHECK(ready(slave,30)==0);
    CHECK(!tcsetattr(slave,TCSANOW,&original));
    CHECK(!tcgetattr(slave,&actual)&&!memcmp(&actual,&original,sizeof(actual)));
    // API26 implements these functions inline through the same ioctl commands.
    memset(&guard.value,0xa5,sizeof(guard.value));errno=77;
    CHECK(!ioctl(slave,TCGETS,&guard.value)&&errno==77&&!memcmp(&guard.value,&original,sizeof(original)));
    for(int action=0;action<3;++action){
        struct termios settings=raw;settings.c_cc[VMIN]=action+1;
        CHECK(!ioctl(slave,TCSETS+action,&settings));
        CHECK(!tcgetattr(slave,&actual)&&actual.c_cc[VMIN]==action+1);
    }
    CHECK(ioctl(-1,TCGETS,&actual)==-1&&errno==EBADF);
    CHECK(ioctl(file,TCSETS,&raw)==-1&&errno==ENOTTY);
    CHECK(!tcsetattr(slave,TCSANOW,&original));
    CHECK(guard.before==0xa5a5a5a5&&guard.after==0xa5a5a5a5);
    return 0;
}
