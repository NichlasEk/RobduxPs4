// Opt-in standalone diagnostic of calls linked into our native executable.
// No engine hooks, payload inspection, allocation replacement, or pointer log.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <unistd.h>
extern void* __real_malloc(size_t);
extern void* cordial_guard_malloc(size_t,uintptr_t);
extern void* __real__Znwm(size_t);
struct site { uintptr_t caller; uint64_t samples,bytes; };
static struct site sites[2048];
static uint64_t sequence[2],filtered,dropped;
static unsigned enabled;
void cordial_native_allocation_profile_begin(void){
    if(access("/app0/client-native-allocation-profile",F_OK)==0)
        __atomic_store_n(&enabled,1,__ATOMIC_RELEASE);
}
static void record(size_t bytes,uintptr_t caller,unsigned kind){
    if(!__atomic_load_n(&enabled,__ATOMIC_RELAXED))return;
    uint64_t n=__atomic_fetch_add(&sequence[kind],1,__ATOMIC_RELAXED);
    if(n%256)return;
    // Standalone shadPS4 native ELF text lives here; Android objects and host
    // emulator addresses are excluded, never emitted as sampled sites.
    if(caller<0x400000u || caller>=0x2000000u){__atomic_fetch_add(&filtered,1,__ATOMIC_RELAXED);return;}
    caller|=(uint64_t)kind<<63;
    unsigned slot=(unsigned)((caller>>4)^(caller>>15))&2047u;
    for(unsigned i=0;i<16;++i){
        struct site* s=&sites[(slot+i)&2047u];uintptr_t expected=0;
        __atomic_compare_exchange_n(&s->caller,&expected,caller,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED);
        if(__atomic_load_n(&s->caller,__ATOMIC_RELAXED)!=caller)continue;
        __atomic_fetch_add(&s->samples,1,__ATOMIC_RELAXED);
        __atomic_fetch_add(&s->bytes,bytes,__ATOMIC_RELAXED);return;
    }
    __atomic_fetch_add(&dropped,1,__ATOMIC_RELAXED);return;
}
void* __wrap_malloc(size_t bytes){
    void* result=cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));
    record(bytes,(uintptr_t)__builtin_return_address(0),0);return result;
}
void* __wrap__Znwm(size_t bytes){
    void* result=__real__Znwm(bytes);
    record(bytes,(uintptr_t)__builtin_return_address(0),1);return result;
}
void cordial_native_allocation_profile_end(FILE* out){
    if(!__atomic_exchange_n(&enabled,0,__ATOMIC_ACQ_REL))return;
    fprintf(out,"NATIVE_ALLOC sampled_every=256 malloc_calls=%llu new_calls=%llu filtered=%llu dropped=%llu\n",
        (unsigned long long)__atomic_load_n(&sequence[0],__ATOMIC_RELAXED),
        (unsigned long long)__atomic_load_n(&sequence[1],__ATOMIC_RELAXED),
        (unsigned long long)__atomic_load_n(&filtered,__ATOMIC_RELAXED),
        (unsigned long long)__atomic_load_n(&dropped,__ATOMIC_RELAXED));
    // Concurrent in-flight allocations can finish recording during this
    // snapshot. These approximate counters are diagnostic, not accounting.
    for(unsigned i=0;i<2048;++i){
        uintptr_t caller=__atomic_load_n(&sites[i].caller,__ATOMIC_RELAXED);
        if(caller)fprintf(out,"NATIVE_ALLOC kind=%u site=0x%llx samples=%llu bytes=%llu\n",
            (unsigned)(caller>>63),(unsigned long long)(caller&~(UINT64_C(1)<<63)),
            (unsigned long long)__atomic_load_n(&sites[i].samples,__ATOMIC_RELAXED),
            (unsigned long long)__atomic_load_n(&sites[i].bytes,__ATOMIC_RELAXED));
    }
}
