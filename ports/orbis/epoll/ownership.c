#include "epoll_shim_ctx.h"
#include <errno.h>
#include <fcntl.h>
extern int cordial_epoll_description_is_queue(const FileDescription*);
extern int cordial_timer_description_is_timer(const FileDescription*);
static int description_owned(int fd, int timer) {
    int saved=errno, owned=0;
    EpollShimCtx* context;
    if(fd>=0 && epoll_shim_ctx_global(&context)==0) {
        FileDescription* desc=epoll_shim_ctx_find_desc(context,fd);
        if(desc){owned=timer?cordial_timer_description_is_timer(desc):cordial_epoll_description_is_queue(desc);file_description_unref(&desc);}
    }
    errno=saved;return owned;
}

int cordial_epoll_native_owned(int fd){return description_owned(fd,0);}
int cordial_timer_native_owned(int fd){return description_owned(fd,1);}

// Android status flags are logical epoll/timer state, not kqueue status flags.
// F_GETFD/F_SETFD still operate on the actual native descriptor.
int cordial_epoll_native_status(int fd, int command, int argument, int* result) {
    if(command!=3 && command!=4)return 0;
    int saved=errno;EpollShimCtx* context;
    FileDescription* desc=NULL;
    if(fd>=0 && epoll_shim_ctx_global(&context)==0)
        desc=epoll_shim_ctx_find_desc(context,fd);
    if(!desc){errno=saved;return 0;}
    if(!cordial_epoll_description_is_queue(desc) && !cordial_timer_description_is_timer(desc)){file_description_unref(&desc);errno=saved;return 0;}
    pthread_mutex_lock(&desc->mutex);
    if(command==3) {
        *result=2|((desc->flags&O_APPEND)?0x400:0)|((desc->flags&O_NONBLOCK)?0x800:0);
    } else if(argument&0x4000) {
        *result=-22; // Linux anonymous epoll/timer descriptors reject O_DIRECT.
    } else {
        const unsigned ignored=3|00000100|00000200|00000400|00001000|00010000|00100000|00200000|00400000|02000000|04000000|00020000;
        if((unsigned)argument&~(ignored|0x400u|0x800u))*result=-95;
        else {desc->flags=((argument&0x400)?O_APPEND:0)|((argument&0x800)?O_NONBLOCK:0);*result=0;}
    }
    pthread_mutex_unlock(&desc->mutex);
    file_description_unref(&desc);errno=saved;return 1;
}
