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
extern "C" int* cordial_guest_errno();
extern "C" int cordial_epoll_native_owned(int);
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
int guest_close(int fd){Error error;return error.finish(epoll_shim_close(fd));}
}
namespace cordial {
Symbols epoll_symbols(){return {
    {"epoll_create",reinterpret_cast<void*>(&create)},
    {"epoll_create1",reinterpret_cast<void*>(&create1)},
    {"epoll_ctl",reinterpret_cast<void*>(&control)},
    {"epoll_wait",reinterpret_cast<void*>(&wait)},
    {"close",reinterpret_cast<void*>(&guest_close)}
};}
}
