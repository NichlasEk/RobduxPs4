#pragma once
#include "resource_event.h"
#include "monotonic_clock.h"
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
namespace cordial::timeline {
inline std::atomic<bool> enabled{false};
inline FILE* stream;
inline std::mutex mutex;
struct Last {uint64_t id,revision; int status; unsigned stage;};
inline std::array<Last,32768> recent{};
inline unsigned lines,part;
inline bool start(){
    stream=std::fopen("/data/cordial-resource-0.log","w");
    if(stream)std::remove("/data/cordial-resource-1.log");
    enabled.store(stream!=nullptr);
    return stream!=nullptr;
}
// Only compare equal samples of equal length; transformed or partial payloads
// cannot be identified by this fingerprint.
inline uint64_t sample(const unsigned char* p,size_t n){
    if(!p || !n)return 0;
    uint64_t h=14695981039346656037ULL;
    for(size_t i=0;i<32 && i<n;++i){h^=p[i];h*=1099511628211ULL;}
    return h ^ n;
}
}
extern "C" void cordial_resource_event(unsigned stage,uint64_t id,uint64_t revision,int status,
                                       const void* payload,size_t bytes){
    using namespace cordial::timeline;
    if(!enabled.load(std::memory_order_relaxed))return;
    const int saved=errno;
    {
        std::lock_guard<std::mutex> guard(mutex);
        auto& r=recent[(id^(id>>23)^(stage*2654435761u))%recent.size()];
        if(stream && (r.stage!=stage || r.id!=id || r.revision!=revision || r.status!=status)){
            r={id,revision,status,stage};
            if(lines && lines%16384==0){
                part^=1;std::fclose(stream);
                stream=std::fopen(part?"/data/cordial-resource-1.log":"/data/cordial-resource-0.log","w");
            }
            if(stream){
                const auto us=cordial::MonotonicClock::now().time_since_epoch().count()/1000;
                std::fprintf(stream,"seq=%u us=%lld stage=%u id=%016llx rev=%llu status=%d bytes=%zu sample=%016llx\n",
                    ++lines,(long long)us,stage,(unsigned long long)id,(unsigned long long)revision,status,bytes,
                    (unsigned long long)sample((const unsigned char*)payload,bytes));
                if(status || (lines%64)==0 || stage>=ENGINE_FAILURE)std::fflush(stream);
            }
        }
    }
    errno=saved;
}
