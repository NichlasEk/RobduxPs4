#include "providers.h"
#include "error.h"
#include <ctime>
#include <cstddef>
#include <cerrno>
extern "C" int* cordial_guest_errno();
namespace {
static_assert(sizeof(time_t)==8 && sizeof(long)==8,"Android time_t/long ABI");
static_assert(sizeof(tm)==56 && alignof(tm)==8,"Android tm ABI");
#define FIELD(name, offset) static_assert(offsetof(tm,name)==offset,"Android " #name " ABI");
FIELD(tm_sec,0) FIELD(tm_min,4) FIELD(tm_hour,8) FIELD(tm_mday,12)
FIELD(tm_mon,16) FIELD(tm_year,20) FIELD(tm_wday,24) FIELD(tm_yday,28)
FIELD(tm_isdst,32) FIELD(tm_gmtoff,40) FIELD(tm_zone,48)
#undef FIELD
struct NativeError {
    int saved=errno;
    NativeError(){errno=0;}
    void failure(){*cordial_guest_errno()=cordial::guest_error(errno?errno:EOVERFLOW,false);}
    ~NativeError(){errno=saved;}
};
tm utc_result{},local_result{};
tm* bridge_gmtime_r(const time_t* t,tm* out) {
    NativeError e;auto* r=::gmtime_r(t,out);if(!r)e.failure();else r->tm_zone="UTC";return r;
}
tm* bridge_localtime_r(const time_t* t,tm* out) {
    NativeError e;auto* r=::localtime_r(t,out);if(!r)e.failure();return r;
}
tm* bridge_gmtime(const time_t* t){return bridge_gmtime_r(t,&utc_result);}
tm* bridge_localtime(const time_t* t){return bridge_localtime_r(t,&local_result);}
time_t bridge_mktime(tm* value) {
    NativeError e;time_t result=::mktime(value);
    // -1 is also a valid second before the epoch. Only errno disambiguates it.
    if(result==time_t(-1)&&errno)e.failure();return result;
}
time_t bridge_time(time_t* value) {
    NativeError e;time_t result=::time(value);if(result==time_t(-1)&&errno)e.failure();return result;
}
double bridge_difftime(time_t a,time_t b){NativeError e;return ::difftime(a,b);}
size_t bridge_strftime(char* out,size_t n,const char* fmt,const tm* value) {
    NativeError e;return ::strftime(out,n,fmt,value);
}
size_t bridge_strftime_l(char* out,size_t n,const char* fmt,const tm* value,void*){return bridge_strftime(out,n,fmt,value);}

void bridge_tzset(){NativeError e;::tzset();}
}
namespace cordial {
Symbols calendar_symbols() {
    bridge_tzset();
    // Real native timezone state shared with all calendar operations, not copies.
    return {{"tzname",static_cast<void*>(::tzname)},
            {"daylight",static_cast<void*>(&::daylight)},
            {"timezone",static_cast<void*>(&::timezone)},
#define CALENDAR(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
            CALENDAR(tzset) CALENDAR(gmtime) CALENDAR(gmtime_r)
            CALENDAR(localtime) CALENDAR(localtime_r) CALENDAR(mktime)
            CALENDAR(time) CALENDAR(difftime) CALENDAR(strftime) CALENDAR(strftime_l)
#undef CALENDAR
    };
}
}
