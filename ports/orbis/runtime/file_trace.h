#pragma once
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdint>
extern "C" int* cordial_guest_errno();
namespace cordial {
// Explicit diagnostic only. Never log paths, buffers or session material.
inline std::atomic<bool> file_trace_enabled{false};
inline std::atomic<unsigned> file_trace_count{0};
inline void file_event(const char* operation, long long handle, unsigned long long requested,
                       long long result, void* caller) {
    if (!file_trace_enabled.load(std::memory_order_relaxed)) return;
    const int native_error=errno;
    int* guest_cell=cordial_guest_errno();
    const int guest_error=*guest_cell;
    const unsigned sequence=file_trace_count.fetch_add(1,std::memory_order_relaxed);
    if(sequence<200000)
        std::fprintf(stderr,"FILE_EVENT seq=%u op=%s handle=%lld requested=%llu result=%lld native_errno=%d caller=%p\n",
                     sequence,operation,handle,requested,result,native_error,caller);
    else if(sequence==200000) std::fprintf(stderr,"FILE_EVENT limit reached\n");
    *guest_cell=guest_error;
    errno=native_error;
}
}
