#include "file_trace.h"
#include "epoll_android.h"
#include "event_counter.h"
#include "message_errors.h"
#include "error.h"
#include "../epoll/api.h"
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdio>
#include <stdio_ext.h>
#include <ctime>
#include <poll.h>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_epoll_native_owned(int);
extern "C" int cordial_timer_native_owned(int);
extern "C" int cordial_shim_timerfd_create(int,int);
extern "C" int cordial_shim_timerfd_settime(int,int,const itimerspec*,itimerspec*);
extern "C" int cordial_shim_timerfd_gettime(int,itimerspec*);
extern "C" ssize_t epoll_shim_read(int,void*,size_t);
extern "C" int real_poll(pollfd*,nfds_t,int);
extern "C" int cordial_timer_owned(int fd){return cordial_timer_native_owned(fd);}
extern "C" int cordial_managed_poll(pollfd* fds,nfds_t count,int timeout){
#ifdef CORDIAL_ORBIS
    // The shared poll provider already translated events to native BSD bits.
    return ::poll(fds,count,timeout);
#else
    return real_poll(fds,count,timeout);
#endif
}

extern "C" int cordial_epoll_native_status(int,int,int,int*);
extern "C" int cordial_epoll_status(int fd,int command,int argument,int* result) {
    int owned=cordial_epoll_native_status(fd,command,argument,result);
    if(owned && *result<0){*cordial_guest_errno()=-*result;*result=-1;}
    return owned;
}
extern "C" int cordial_epoll_owned(int fd){return cordial_epoll_native_owned(fd);}
extern "C" int cordial_epoll_backend_close(int fd) {
    int result;if(cordial::events::close_native(fd,result))return result;
    cordial::net::forget_message_error(fd);return ::close(fd);
}
namespace {
int close_stream(int, void* stream){return ::fclose(static_cast<FILE*>(stream));}
}
extern "C" int cordial_native_fclose(FILE* stream) {
    // Flush before taking epoll ownership locks: a peer may need those locks
    // before draining the socket. As with fclose, callers must exclude any
    // concurrent use of this FILE during its destruction.
    const int flushed=::fflush(stream), flush_error=errno;
    // fclose discards unwritten data on failure. Purge it now so libc cannot
    // retry a blocking write from the close callback under epoll locks.
    ::__fpurge(stream);
    errno=0;
    const int closed=cordial_epoll_close_with(::fileno(stream), close_stream, stream);
    if(flushed<0){errno=flush_error;return EOF;}
    return closed;
}
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}int finish(int rc){if(rc<0)*cordial_guest_errno()=cordial::guest_error(errno,false);return rc;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
int create1(int flags) {
    Error error;if(flags&~0x80000)return fail(22);
    int fd=cordial_shim_epoll_create1(flags?O_CLOEXEC:0);
    if(fd>=0 && ::fcntl(fd,F_SETFD,flags?FD_CLOEXEC:0)<0) {
        int saved=errno;epoll_shim_close(fd);errno=saved;fd=-1;
    }
    return error.finish(fd);
}
int create(int size){if(size<=0)return fail(22);return create1(0);}
int control(int eq,int operation,int fd,CordialEpollEvent* event) {
    Error error;
    if(operation!=1&&operation!=2&&operation!=3)return fail(22);
    if(operation!=2) {
        if(!event)return fail(14);
        constexpr uint32_t supported=1|2|4|8|16|0x2000|0x40000000u|0x80000000u;
        if(event->events&~supported)return fail(95);
    }
    return error.finish(cordial_shim_epoll_ctl(eq,operation,fd,event));
}
int wait(int eq,CordialEpollEvent* events,int maximum,int timeout) {
    Error error;
    static_assert(sizeof(CordialEpollEvent)==12 && offsetof(CordialEpollEvent,data)==4,"Android packed epoll ABI");
    if(maximum<=0||maximum>INT_MAX/12)return fail(22);
    if(!events)return fail(14);
    return error.finish(cordial_shim_epoll_wait(eq,events,maximum,timeout));
}
int guest_close(int fd){Error error;int result=error.finish(epoll_shim_close(fd));cordial::file_event("close",fd,0,result,__builtin_return_address(0));return result;}
int guest_timer_create(int clock,int flags) {
    Error error;
    if(flags&~(0x80000|0x800))return fail(22);
    if(clock!=1)return fail(clock==0 || clock==7 || clock==8 || clock==9?95:22);
#ifdef CORDIAL_ORBIS
    constexpr int native_clock=4;
#else
    constexpr int native_clock=CLOCK_MONOTONIC;
#endif
    int fd=cordial_shim_timerfd_create(native_clock,((flags&0x80000)?O_CLOEXEC:0)|((flags&0x800)?O_NONBLOCK:0));
    if(fd>=0 && ::fcntl(fd,F_SETFD,(flags&0x80000)?FD_CLOEXEC:0)<0){int saved=errno;epoll_shim_close(fd);errno=saved;fd=-1;}
    return error.finish(fd);
}
int timer_set(int fd,int flags,const itimerspec* value,itimerspec* old) {
    Error error;
    static_assert(sizeof(itimerspec)==32 && offsetof(itimerspec,it_value)==16 && sizeof(timespec)==16 && offsetof(timespec,tv_nsec)==8,"Android x86-64 timer ABI");
    if(!value)return fail(14);
    if(flags&~3)return fail(22);
    // Snapshot input before copyback, including aliased new/old arguments.
    itimerspec input=*value, output{};
    int rc=cordial_shim_timerfd_settime(fd,flags,&input,old?&output:nullptr);
    if(!rc && old)*old=output;
    return error.finish(rc);
}
int timer_get(int fd,itimerspec* value) {
    Error error;if(!value)return fail(14);itimerspec output{};
    int rc=cordial_shim_timerfd_gettime(fd,&output);if(!rc)*value=output;
    return error.finish(rc);
}

}
extern "C" long cordial_timer_read(int fd,void* buffer,unsigned long size){
    Error error;if(size<8)return fail(22);if(!buffer)return fail(14);
    ssize_t rc=epoll_shim_read(fd,buffer,size);
    if(rc<0)*cordial_guest_errno()=cordial::guest_error(errno,false);
    return rc;
}
namespace cordial {
Symbols epoll_symbols(){return {
    {"timerfd_create",reinterpret_cast<void*>(&guest_timer_create)},
    {"timerfd_settime",reinterpret_cast<void*>(&timer_set)},
    {"timerfd_gettime",reinterpret_cast<void*>(&timer_get)},
    {"epoll_create",reinterpret_cast<void*>(&create)},
    {"epoll_create1",reinterpret_cast<void*>(&create1)},
    {"epoll_ctl",reinterpret_cast<void*>(&control)},
    {"epoll_wait",reinterpret_cast<void*>(&wait)},
    {"close",reinterpret_cast<void*>(&guest_close)}
};}
}
