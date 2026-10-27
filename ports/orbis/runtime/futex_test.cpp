#include "futex.h"
#include "monotonic_clock.h"
#include "providers.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <cerrno>
#include <ctime>
#include <initializer_list>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern "C" int* cordial_guest_errno();
namespace cordial {
int test_futex(){
    uint32_t word=7;FutexTime zero{0,0},invalid{0,1000000000};
    auto syscall=reinterpret_cast<long(*)(long,...)>(process_control_symbols().at("syscall"));
    CHECK(syscall(202L,&word,128,8,static_cast<void*>(nullptr))==-1&&*cordial_guest_errno()==11);
    CHECK(syscall(202L,&word,129,1)==0);
    CHECK(syscall(202L,&word,137,7,&zero,static_cast<void*>(nullptr),1u)==-1&&*cordial_guest_errno()==110);
    CHECK(syscall(202L,&word,138,1,static_cast<void*>(nullptr),static_cast<void*>(nullptr),0u)==-1&&*cordial_guest_errno()==22);
    errno=1234;CHECK(futex(&word,128,8,nullptr,0)==-1&&*cordial_guest_errno()==11&&errno==1234);
    CHECK(futex(&word,128,7,&zero,0)==-1&&*cordial_guest_errno()==110);
    CHECK(futex(&word,128,7,&invalid,0)==-1&&*cordial_guest_errno()==22);
    CHECK(futex(nullptr,128,0,nullptr,0)==-1&&*cordial_guest_errno()==14);
    CHECK(futex(&word,129,-1,nullptr,0)==-1&&*cordial_guest_errno()==22);
    CHECK(futex(&word,137,7,&zero,0)==-1&&*cordial_guest_errno()==22);
    CHECK(futex(&word,131,7,nullptr,0)==-1&&*cordial_guest_errno()==38);
    for(int clockflag:{0,256})CHECK(futex(&word,137|clockflag,7,&zero,1)==-1&&*cordial_guest_errno()==110);
    std::atomic<int> done{0},bad{0};FutexTime limit{3,0};
    std::thread a([&]{if(futex(&word,128,7,&limit,0)!=0)++bad;++done;});
    std::thread b([&]{if(futex(&word,128,7,&limit,0)!=0)++bad;++done;});
    auto until=MonotonicClock::now()+std::chrono::seconds(2);
    while(futex_waiters()!=2&&MonotonicClock::now()<until)std::this_thread::yield();
    bool queued=futex_waiters()==2;long first=futex(&word,129,1,nullptr,0);long second=futex(&word,129,100,nullptr,0);
    a.join();b.join();CHECK(queued&&first==1&&second==1&&done==2&&!bad&&futex_waiters()==0);
    // Different masks and addresses must not steal each other's wakeups.
    uint32_t other=7;done=0;bad=0;
    auto now=MonotonicClock::now().time_since_epoch()+std::chrono::seconds(3);
    auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();FutexTime deadline{ns/1000000000,ns%1000000000};
    std::thread c([&]{if(syscall(202L,&word,137,7,&deadline,static_cast<void*>(nullptr),1u)!=0)++bad;++done;});
    std::thread d([&]{if(futex(&word,137,7,&deadline,2)!=0)++bad;++done;});
    until=MonotonicClock::now()+std::chrono::seconds(2);
    while(futex_waiters()!=2&&MonotonicClock::now()<until)std::this_thread::yield();
    queued=futex_waiters()==2;long unrelated=futex(&other,129,3,nullptr,0);
    first=syscall(202L,&word,138,10,static_cast<void*>(nullptr),static_cast<void*>(nullptr),1u);second=futex(&word,138,10,nullptr,2);
    c.join();d.join();CHECK(queued&&unrelated==0&&first==1&&second==1&&!bad&&done==2&&futex_waiters()==0);
    FutexTime short_wait{0,20000000};auto began=MonotonicClock::now();
    CHECK(futex(&word,128,7,&short_wait,0)==-1&&*cordial_guest_errno()==110);
    auto elapsed=MonotonicClock::now()-began;CHECK(elapsed>=std::chrono::milliseconds(10)&&elapsed<std::chrono::seconds(2));
    CHECK(word==7&&futex(&word,129,1,nullptr,0)==0);
    // Absolute deadlines must use the guest clock's epoch, not SDK chrono's.
    auto guest_clock=reinterpret_cast<int(*)(int,timespec*)>(clock_symbols().at("clock_gettime"));
    for(int clock:{0,1}){
        timespec now{};CHECK(guest_clock(clock,&now)==0);
        FutexTime end{now.tv_sec,now.tv_nsec+20000000};
        if(end.nanoseconds>=1000000000){++end.seconds;end.nanoseconds-=1000000000;}
        // Rescue a wrong-clock implementation so the negative control is bounded.
        std::thread rescue([&]{std::this_thread::sleep_for(std::chrono::milliseconds(200));futex(&word,129,1,nullptr,0);});
        const long result=futex(&word,137|(clock==0?256:0),7,&end,UINT32_MAX);
        const int error=*cordial_guest_errno();timespec after{};
        const int sampled=guest_clock(clock,&after);rescue.join();
        const int64_t elapsed=(after.tv_sec-now.tv_sec)*1000000000LL+after.tv_nsec-now.tv_nsec;
        CHECK(sampled==0&&result==-1&&error==110&&futex_waiters()==0);
        CHECK(elapsed>=10000000&&elapsed<150000000);
    }
    return 0;
}
}
