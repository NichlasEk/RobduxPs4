#pragma once
#include "diagnostic_report.h"
#include <cstdint>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace cordial {
inline std::atomic<bool> tls_trace_enabled{false};
inline std::atomic<unsigned> tls_trace_count{0};
// Observe changes, not pointed-to data. A clear during destructor dispatch is
// valid POSIX behaviour, so a transition is evidence rather than an error.
inline void tls_event(const char* operation,int32_t key,int result,bool nonnull,int match,void* caller){
    if(!tls_trace_enabled.load(std::memory_order_relaxed))return;
    const int saved=errno;int* cell=cordial_guest_errno();const int guest=*cell;
    unsigned seq=tls_trace_count.fetch_add(1,std::memory_order_relaxed);
    if(seq<16384){
        char thread[33]{};
#ifdef CORDIAL_ORBIS
        int error=scePthreadGetname(scePthreadSelf(),thread);
#else
        int error=pthread_getname_np(pthread_self(),thread,sizeof(thread));
#endif
        diagnostic_report(stderr,"TLS_EVENT seq=%u op=%s key=%d result=%d nonnull=%d readback_match=%d thread=%s caller=%p\n",seq,operation,key,result,nonnull,match,error?"<unknown>":thread,caller);
    }else if(seq==16384)diagnostic_report(stderr,"TLS_EVENT limit reached\n");
    *cell=guest;errno=saved;
}
inline void tls_get_event(int32_t key,const void* value,bool known,void* caller){
    if(!tls_trace_enabled.load(std::memory_order_relaxed))return;
    struct Slot {int32_t key;const void* value;bool used;};
    static thread_local Slot slots[256]{};
    for(auto& slot:slots){
        if(slot.used&&slot.key!=key)continue;
        if(!slot.used||slot.value!=value||!known){
            tls_event("get",key,known?0:22,value!=nullptr,-1,caller);
            slot={key,value,true};
        }
        return;
    }
    // Never silently claim complete coverage when a thread exceeds the census.
    static thread_local bool full=false;
    if(!full){full=true;tls_event("thread_slots_full",key,28,false,-1,caller);}
}
}
