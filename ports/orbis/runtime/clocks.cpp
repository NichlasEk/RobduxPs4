#include "providers.h"
#include "error.h"
#include <ctime>
#include <sys/time.h>
#include <cerrno>
#include <cstdint>
#include <climits>
#include <cstddef>
extern "C" int* cordial_guest_errno();
#ifdef CORDIAL_ORBIS
extern "C" int native_timezone(void*) __asm__("sceKernelGettimezone");
#endif
namespace {
static_assert(sizeof(timespec)==16&&offsetof(timespec,tv_nsec)==8&&sizeof(timeval)==16&&offsetof(timeval,tv_usec)==8,"Android x86-64 time structures");
static_assert(sizeof(clock_t)==8&&sizeof(time_t)==8&&CLOCKS_PER_SEC==1000000,"Android clock units");
struct Zone {int minutes_west,dst_time;};
static_assert(sizeof(Zone)==8,"Android timezone ABI");
struct NativeError {int saved=errno;NativeError(){errno=0;}~NativeError(){errno=saved;}};
int fail(int value){*cordial_guest_errno()=value;return -1;}
int native_failure(){return fail(cordial::guest_error(errno?errno:EIO,false));}
bool clock_id(int android,int& native){
#ifdef CORDIAL_ORBIS
    // FreeBSD/Orbis ABI, not the Linux numbers in the SDK's time.h.
    switch(android){case 0:native=0;break;case 1:native=4;break;case 2:native=2;break;
        case 3:native=14;break;case 5:native=10;break;case 6:native=12;break;default:return false;}
#else
    switch(android){case 0:native=CLOCK_REALTIME;break;case 1:native=CLOCK_MONOTONIC;break;
        case 2:native=CLOCK_PROCESS_CPUTIME_ID;break;case 3:native=CLOCK_THREAD_CPUTIME_ID;break;
        case 5:native=CLOCK_REALTIME_COARSE;break;case 6:native=CLOCK_MONOTONIC_COARSE;break;default:return false;}
#endif
    return true;
}
int bridge_clock_gettime(int clock,timespec* output){
    NativeError saved;int native;if(!clock_id(clock,native))return fail(22);
    if(!output)return fail(14);timespec value{};
    if(::clock_gettime(native,&value))return native_failure();
    *output=value;return 0;
}
int bridge_clock_getres(int clock,timespec* output){
    NativeError saved;int native;if(!clock_id(clock,native))return fail(22);
    // Query the actual backend even for NULL; do not fabricate clock support.
    timespec value{};if(::clock_getres(native,&value))return native_failure();
    if(output)*output=value;return 0;
}
int bridge_gettimeofday(timeval* output,Zone* zone){
    NativeError saved;timespec value{};Zone timezone{};
    if(output&&::clock_gettime(0,&value))return native_failure();
    if(zone){
#ifdef CORDIAL_ORBIS
        int error=native_timezone(&timezone);if(error)return fail(cordial::guest_error(error));
#else
        timeval ignored{};if(::gettimeofday(&ignored,&timezone))return native_failure();
#endif
    }
    if(output)*output={value.tv_sec,value.tv_nsec/1000};
    if(zone)*zone=timezone;
    return 0;
}
clock_t bridge_clock(){
    timespec value{};if(bridge_clock_gettime(2,&value))return -1;
    if(value.tv_sec<0||value.tv_sec>(LONG_MAX-value.tv_nsec/1000)/1000000)return fail(75);
    return value.tv_sec*1000000+value.tv_nsec/1000;
}
int bridge_nanosleep(const timespec* request,timespec* remaining){
    NativeError saved;if(!request)return fail(14);
    const timespec value=*request;
    if(value.tv_sec<0||value.tv_nsec<0||value.tv_nsec>=1000000000)return fail(22);
    // Bound the native duration conversion; never wrap a huge request negative.
    if(value.tv_sec>(INT64_MAX-value.tv_nsec)/1000000000)return fail(75);
    timespec left{};int result=::nanosleep(&value,&left);
    if(result){int error=errno;if(error==EINTR&&remaining)*remaining=left;return native_failure();}
    return 0;
}
}
namespace cordial {
Symbols clock_symbols(){return {
#define CLOCK(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    CLOCK(clock_gettime) CLOCK(clock_getres) CLOCK(gettimeofday) CLOCK(clock) CLOCK(nanosleep)
#undef CLOCK
};}
}
