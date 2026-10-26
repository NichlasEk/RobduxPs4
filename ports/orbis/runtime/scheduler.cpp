#include "providers.h"
#include "error.h"
#include <cerrno>
#include <sched.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" int native_scheduler_get(OrbisPthread,int*,int*) __asm__("scePthreadGetschedparam");
extern "C" int native_scheduler_set(OrbisPthread,int,const int*) __asm__("scePthreadSetschedparam");
#endif
extern "C" int* cordial_guest_errno();
namespace {
// These describe the Android policy domain, not Orbis's native priority scale.
// A range query does not select a policy or establish native scheduling support.
int priority_range(int policy, bool maximum) {
    switch (policy) {
        case 1: case 2: return maximum ? 99 : 1; // FIFO, RR.
        case 0: case 3: case 5: case 6: case 7: return 0; // NORMAL/BATCH/IDLE/DEADLINE/EXT.
        default: {
            const int saved=errno;
            *cordial_guest_errno()=22;
            errno=saved;return -1;
        }
    }
}
int guest_sched_get_priority_max(int policy){return priority_range(policy,true);}
int guest_sched_get_priority_min(int policy){return priority_range(policy,false);}
int guest_sched_getscheduler(int target) {
    struct Preserve { int saved=errno; ~Preserve(){errno=saved;} } preserve;
    auto fail=[](int error){*cordial_guest_errno()=error;return -1;};
    if(target<0)return fail(22);
#ifdef CORDIAL_ORBIS
    if(target && target!=scePthreadGetthreadid())return fail(95);
    int policy=0,priority=0;
    int error=cordial::guest_error(native_scheduler_get(scePthreadSelf(),&policy,&priority));
    if(error)return fail(error);
    // Policy identity can be translated even where priority conversion is absent.
    switch(policy){case 1:return 1;case 2:return 0;case 3:return 2;default:return fail(95);}
#else
    int policy=::sched_getscheduler(target);
    return policy<0?fail(cordial::guest_error(errno?errno:EIO,false)):policy;
#endif
}
int guest_sched_getparam(int target,int* priority) {
    struct Preserve { int saved=errno; ~Preserve(){errno=saved;} } preserve;
    auto fail=[](int error){*cordial_guest_errno()=error;return -1;};
    if(target<0)return fail(22);
    if(!priority)return fail(14);
#ifdef CORDIAL_ORBIS
    if(target && target!=scePthreadGetthreadid())return fail(95);
    int policy=0,native_priority=0;
    int error=cordial::guest_error(native_scheduler_get(scePthreadSelf(),&policy,&native_priority));
    if(error)return fail(error);
    if(policy!=2)return fail(95); // No validated native real-time priority mapping.
    *priority=0;return 0;
#else
    struct sched_param native{};
    if(::sched_getparam(target,&native))return fail(cordial::guest_error(errno?errno:EIO,false));
    *priority=native.sched_priority;return 0;
#endif
}
int guest_sched_setscheduler(int target, int policy, const int* priority) {
    struct Preserve { int saved=errno; ~Preserve(){errno=saved;} } preserve;
    auto fail=[](int error){*cordial_guest_errno()=error;return -1;};
    if(target<0)return fail(22);
    if(!priority)return fail(14);
    constexpr int reset=0x40000000;
    int base=policy&~reset;
    // DEADLINE requires sched_setattr, not this sched_param interface.
    if(base!=0 && base!=1 && base!=2 && base!=3 && base!=5 && base!=7)return fail(22);
    if((base==1 || base==2)?(*priority<1 || *priority>99):(*priority!=0))return fail(22);
#ifdef CORDIAL_ORBIS
    // Linux pid arguments are task IDs. Do not send them to a BSD process API.
    if(target && target!=scePthreadGetthreadid())return fail(95);
    if(base!=0 || (policy&reset))return fail(95);
    int current_policy=0,current_priority=0;
    auto self=scePthreadSelf();
    int error=cordial::guest_error(native_scheduler_get(self,&current_policy,&current_priority));
    if(error)return fail(error);
    // Keep the native normal-thread priority when already OTHER. When changing
    // policy, select the native OTHER default rather than an Android integer.
    const int native_priority=current_policy==2?current_priority:900;
    error=cordial::guest_error(native_scheduler_set(self,2,&native_priority));
    return error?fail(error):0;
#else
    struct sched_param native{};native.sched_priority=*priority;
    int result=::sched_setscheduler(target,policy,&native);
    return result?fail(cordial::guest_error(errno?errno:EIO,false)):0;
#endif
}
int guest_sched_getcpu(){
    const int saved=errno;
#ifdef CORDIAL_ORBIS
    int result=sceKernelGetCurrentCpu();
    if(result<0){*cordial_guest_errno()=cordial::guest_error(result);result=-1;}
#else
    errno=0;int result=::sched_getcpu();
    if(result<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);
#endif
    errno=saved;return result;
}
int guest_sched_yield(){
    const int saved=errno;
#ifdef CORDIAL_ORBIS
    // OpenOrbis exposes the native pthread yield as void. Its return register
    // is not a POSIX status. Call the scheduler, then report completed request.
    scePthreadYield();
    errno=saved;return 0;
#else
    int result=::sched_yield();int error=errno;errno=saved;
    if(result)*cordial_guest_errno()=cordial::guest_error(error?error:EIO,false);
    return result;
#endif
}
}
namespace cordial {
Symbols scheduler_symbols(){return {{"sched_getparam",reinterpret_cast<void*>(&guest_sched_getparam)},
    {"sched_getscheduler",reinterpret_cast<void*>(&guest_sched_getscheduler)},
    {"sched_setscheduler",reinterpret_cast<void*>(&guest_sched_setscheduler)},
    {"sched_getcpu",reinterpret_cast<void*>(&guest_sched_getcpu)},
    {"sched_yield",reinterpret_cast<void*>(&guest_sched_yield)},
    {"sched_get_priority_max",reinterpret_cast<void*>(&guest_sched_get_priority_max)},
    {"sched_get_priority_min",reinterpret_cast<void*>(&guest_sched_get_priority_min)}};}
}
