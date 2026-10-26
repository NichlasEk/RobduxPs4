#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>
#include <stdarg.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
ssize_t real_read(int fd,void* data,size_t size){return read(fd,data,size);}
ssize_t real_write(int fd,const void* data,size_t size){return write(fd,data,size);}
// Optional runtime ownership hook. The standalone native probe has no guest
// descriptors, so its backend remains plain close.
__attribute__((weak)) int cordial_epoll_backend_close(int fd){return close(fd);}
#ifndef CORDIAL_ORBIS
extern void cordial_host_forget(int);
#endif
int real_close(int fd){
#ifndef CORDIAL_ORBIS
    cordial_host_forget(fd);
#endif
    return cordial_epoll_backend_close(fd);
}
int real_fcntl(int fd,int cmd,...) {
    int arg=0;
    if(cmd!=F_GETFD && cmd!=F_GETFL){va_list ap;va_start(ap,cmd);arg=va_arg(ap,int);va_end(ap);}
    return fcntl(fd,cmd,arg);
}
#ifndef CORDIAL_ORBIS
extern int cordial_kqueue_poll_dup(int);
#endif
// Shared Android poll adds one private wake fd to its 65535 guest entries.
int real_poll(struct pollfd* fds,nfds_t count,int timeout){
#ifdef CORDIAL_ORBIS
    if(count>65536){errno=EINVAL;return -1;}
    struct pollfd* native=calloc(count?count:1,sizeof(*native));
    if(!native)return -1;
    for(nfds_t i=0;i<count;++i) {
        unsigned flags=(unsigned short)fds[i].events;
        if(flags&~0x3ffu){free(native);errno=ENOTSUP;return -1;}
        native[i].fd=fds[i].fd;
        native[i].events=(flags&0xff)|((flags&0x100)?4:0)|((flags&0x200)?0x100:0);
    }
    int result=poll(native,count,timeout),error=errno;
    if(result>=0)for(nfds_t i=0;i<count;++i) {
        unsigned flags=(unsigned short)native[i].revents;
        fds[i].revents=(flags&0xff)|((flags&0x100)?0x200:0)|((flags&4)&&(fds[i].events&0x100)?0x100:0);
    }
    free(native);errno=error;return result;
#else
    if(count>65536){errno=EINVAL;return -1;}
    struct pollfd* native=calloc(count?count:1,sizeof(*native));
    if(!native)return -1;
    memcpy(native,fds,count*sizeof(*native));
    for(nfds_t i=0;i<count;++i)if(fds[i].fd>=0) {
        int fd=cordial_kqueue_poll_dup(fds[i].fd);
        if(fd>=0)native[i].fd=fd;
        else if(errno!=ENOENT){int e=errno;for(nfds_t j=0;j<i;++j)if(native[j].fd!=fds[j].fd)close(native[j].fd);free(native);errno=e;return -1;}
    }
    int result=poll(native,count,timeout),error=errno;
    for(nfds_t i=0;i<count;++i){fds[i].revents=native[i].revents;if(native[i].fd!=fds[i].fd)close(native[i].fd);}
    free(native);errno=error;return result;
#endif
}
int real_ppoll(struct pollfd* fds,nfds_t count,const struct timespec* timeout,const sigset_t* mask) {
    // Epoll_wait has no signal-mask argument. Atomic signal waits need a native
    // primitive; never simulate them by changing the mask around poll.
    if(mask){errno=ENOTSUP;return -1;}
    int ms=-1;
    if(timeout){
        if(timeout->tv_sec<0 || timeout->tv_nsec<0 || timeout->tv_nsec>=1000000000){errno=EINVAL;return -1;}
        if(timeout->tv_sec>INT_MAX/1000)ms=INT_MAX;
        else {long long value=timeout->tv_sec*1000LL+(timeout->tv_nsec+999999)/1000000;ms=value>INT_MAX?INT_MAX:value;}
    }
    return real_poll(fds,count,ms);
}
