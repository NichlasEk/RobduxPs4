#include "file_times.h"
#include "paths.h"
#include "error.h"
#include <cstdint>
#include <cstring>
#include <utime.h>
#include <sys/time.h>
#ifdef CORDIAL_ORBIS
extern "C" int32_t sceKernelUtimes(const char*,const struct timeval*);
#endif
extern "C" int* cordial_guest_errno();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}};
struct AndroidTimes {int64_t access,modification;};
struct AndroidTimeval {int64_t seconds,microseconds;};
int apply(const char* path,const timeval* times){
    std::string absolute;
    if(!cordial::guest_path(path,absolute)){*cordial_guest_errno()=cordial::guest_error(errno,false);return -1;}
#ifdef CORDIAL_ORBIS
    static_assert(sizeof(timeval)==16&&sizeof(time_t)==8,"native timestamp ABI");
    int result=sceKernelUtimes(absolute.c_str(),times);
    if(result<0){*cordial_guest_errno()=cordial::guest_error(result);return -1;}
    return 0;
#else
    errno=0;int result=::utimes(absolute.c_str(),times);
    if(result<0)*cordial_guest_errno()=cordial::guest_error(errno,false);
    return result;
#endif
}
int update(const char* path,const AndroidTimes* input){
    Error guard;AndroidTimes times{};if(input)std::memcpy(&times,input,sizeof(times));
    const timeval native[2]={{times.access,0},{times.modification,0}};
    return apply(path,input?native:nullptr);
}
int update_microseconds(const char* path,const AndroidTimeval* input){
    Error guard;AndroidTimeval times[2]{};if(input)std::memcpy(times,input,sizeof(times));
    for(const auto& t:times)if(t.microseconds<0||t.microseconds>=1000000){*cordial_guest_errno()=22;return -1;}
    const timeval native[2]={{times[0].seconds,times[0].microseconds},{times[1].seconds,times[1].microseconds}};
    return apply(path,input?native:nullptr);
}
}
namespace cordial {Symbols file_time_symbols(){return {{"utime",reinterpret_cast<void*>(&update)},{"utimes",reinterpret_cast<void*>(&update_microseconds)}};}}
