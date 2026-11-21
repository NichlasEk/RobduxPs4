#pragma once
#include "diagnostic_report.h"
#include <pthread.h>

namespace cordial {
// Only live during the weekend client's Activity startup. Record metadata,
// never descriptor contents. Keep each producer bounded independently.
inline std::atomic<FILE*> surface_trace_log{nullptr};
inline std::atomic<unsigned> surface_trace_phase{0};
inline void surface_trace(const char *operation,long first,long second,long result,void *caller){
    FILE *log=surface_trace_log.load(std::memory_order_acquire);
    if(!log)return;
    const int saved=errno;
    static thread_local unsigned phase=0,count=0;
    unsigned current=surface_trace_phase.load(std::memory_order_relaxed);
    if(current!=phase){phase=current;count=0;}
    if(count<128){
        ++count;
        diagnostic_report(log,"SURFACE phase=%u thread=%lx op=%s arg1=%ld arg2=%ld result=%ld caller=%p\n",
                          phase,(unsigned long)pthread_self(),operation,first,second,result,caller);
    }
    errno=saved;
}
}
