#pragma once
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cerrno>
#include <unistd.h>
namespace cordial {
// Format into thread-local stack storage, then serialize direct descriptor
// writes. OpenOrbis FILE buffering is not reliable for concurrent JNI traces.
inline int diagnostic_report(FILE* stream,const char* format,...){
    const int saved=errno;char record[4096];va_list args;va_start(args,format);
    int length=std::vsnprintf(record,sizeof(record),format,args);va_end(args);
    if(!stream||length<0||size_t(length)>=sizeof(record)){errno=saved;return -1;}
    static std::atomic_flag busy=ATOMIC_FLAG_INIT;
    while(busy.test_and_set(std::memory_order_acquire)){}
    size_t done=0;int fd=fileno(stream);
    while(done<size_t(length)){ssize_t n=write(fd,record+done,size_t(length)-done);if(n>0)done+=size_t(n);else if(n<0&&errno==EINTR)continue;else break;}
    busy.clear(std::memory_order_release);errno=saved;
    return done==size_t(length)?length:-1;
}
}
