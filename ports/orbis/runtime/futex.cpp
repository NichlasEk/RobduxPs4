#include "futex.h"
#include "menu_profile.h"
#include "monotonic_clock.h"
#include <mutex>
#include <condition_variable>
#include <list>
#include <chrono>
#include <cerrno>
#include <ctime>
#include <limits>
#include <system_error>
#include <pthread.h>
extern "C" int* cordial_guest_errno();
namespace {
struct Waiter {uint32_t* word;uint32_t mask;bool ready=false;std::condition_variable changed;unsigned profile_slot=0;};
std::mutex mutex;std::list<Waiter*> waiting;
long fail(int e){*cordial_guest_errno()=e;return -1;}
struct SavedErrno {int value=errno;~SavedErrno(){errno=value;}};
template<class Clock,class Duration>
long wait_until(Waiter& waiter,std::unique_lock<std::mutex>& lock,std::chrono::time_point<Clock,Duration> deadline){
#ifdef CORDIAL_ORBIS
    // SDK libc++ assumes Linux ETIMEDOUT, while Orbis returns 60. Like the
    // codec adapter, use the native POSIX ABI and recheck the requested clock.
    while(!waiter.ready){
        auto remaining=std::chrono::duration_cast<std::chrono::nanoseconds>(deadline-Clock::now()).count();
        if(remaining<=0)return fail(110);
        if(remaining>1000000000LL)remaining=1000000000LL;
        timespec absolute{};if(clock_gettime(CLOCK_REALTIME,&absolute))return fail(5);
        absolute.tv_nsec+=remaining;absolute.tv_sec+=absolute.tv_nsec/1000000000LL;absolute.tv_nsec%=1000000000LL;
        int result=pthread_cond_timedwait(waiter.changed.native_handle(),lock.mutex()->native_handle(),&absolute);
        if(result&&result!=ETIMEDOUT)return fail(5);
    }
    return 0;
#else
    return waiter.changed.wait_until(lock,deadline,[&]{return waiter.ready;})?0:fail(110);
#endif
}

}
namespace cordial {
unsigned futex_waiters(){std::lock_guard<std::mutex> lock(mutex);return waiting.size();}
long futex(uint32_t* word,int operation,int value,const FutexTime* timeout,uint32_t mask){
    SavedErrno saved;
    const int command=operation&127;const bool realtime=operation&256;
    if((operation&~(127|128|256))||(command!=0&&command!=1&&command!=9&&command!=10))return fail(38);
    if(!word)return fail(14);
    if(reinterpret_cast<uintptr_t>(word)&3)return fail(22);
    if(realtime&&command!=9)return fail(38);
    if(command==0||command==1)mask=UINT32_MAX;
    if(!mask)return fail(22);
    try{
        std::unique_lock<std::mutex> lock(mutex);
        if(command==1||command==10){
            if(value<0)return fail(22);
            int count=0;for(auto* w:waiting){
                if(count==value)break;
                if(w->word==word&&!w->ready&&(w->mask&mask)){w->ready=true;++count;cordial_menu_profile_wake_target(w->profile_slot);w->changed.notify_one();}
            }
            cordial_menu_profile_wake(count);
            return count;
        }
        if(timeout&&(timeout->seconds<0||timeout->nanoseconds<0||timeout->nanoseconds>=1000000000||timeout->seconds>(INT64_MAX-timeout->nanoseconds)/1000000000))return fail(22);
        if(__atomic_load_n(word,__ATOMIC_SEQ_CST)!=static_cast<uint32_t>(value))return fail(11);
        Waiter waiter{word,mask};
        // Comparison and queue insertion share the wake lock: no lost wake.
        waiting.push_back(&waiter);
        struct Remove {Waiter* waiter;~Remove(){waiting.remove(waiter);}} remove{&waiter};
        struct ProfileWait {
            unsigned slot;Waiter& waiter;
            ~ProfileWait(){cordial_menu_profile_wait_end(slot,waiter.ready);}
        } profile{cordial_menu_profile_wait_begin(),waiter};
        waiter.profile_slot=profile.slot;
        cordial_menu_profile_wait_context(profile.slot,reinterpret_cast<uintptr_t>(word),operation,timeout!=nullptr,
            timeout?static_cast<uint64_t>(timeout->seconds)*1000000000u+timeout->nanoseconds:0);
        if(!timeout){waiter.changed.wait(lock,[&]{return waiter.ready;});return 0;}
        using Nanoseconds=std::chrono::nanoseconds;
        int64_t ns=timeout->seconds*1000000000+timeout->nanoseconds;
        if(command==0){
            auto now=MonotonicClock::now();auto available=std::chrono::duration_cast<Nanoseconds>(MonotonicClock::time_point::max()-now).count();
            auto end=now+Nanoseconds(ns>available?available:ns);
            return wait_until(waiter,lock,end);
        }
        // WAIT_BITSET uses an absolute deadline, monotonic unless REALTIME.
        if(realtime){auto end=std::chrono::system_clock::time_point(std::chrono::duration_cast<std::chrono::system_clock::duration>(Nanoseconds(ns)));return wait_until(waiter,lock,end);}
        auto end=MonotonicClock::time_point(std::chrono::duration_cast<MonotonicClock::duration>(Nanoseconds(ns)));return wait_until(waiter,lock,end);
    }catch(const std::bad_alloc&){return fail(12);}
    catch(const std::system_error&){return fail(5);}
}
}
