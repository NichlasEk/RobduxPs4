#pragma once
#include <chrono>
#include <cstdint>
#include <ctime>
#include <cerrno>
#include <system_error>
namespace cordial {
// SDK libc++ calls clock_gettime(1) for steady_clock. On Orbis 1 is CPU
// time, not monotonic time. Match the Android clock adapter's actual epoch.
struct MonotonicClock {
    using duration=std::chrono::nanoseconds;
    using rep=duration::rep;
    using period=duration::period;
    using time_point=std::chrono::time_point<MonotonicClock>;
    static constexpr bool is_steady=true;
    static time_point now(){
        timespec value{};
#ifdef CORDIAL_ORBIS
        constexpr int id=4;
#else
        constexpr int id=CLOCK_MONOTONIC;
#endif
        if(::clock_gettime(id,&value))throw std::system_error(errno,std::generic_category(),"monotonic clock");
        return time_point(std::chrono::seconds(value.tv_sec)+duration(value.tv_nsec));
    }
};
}
