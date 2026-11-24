#pragma once
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include "monotonic_clock.h"
#include "providers.h"

namespace cordial {
// Both names must be exclusively ours before rename is allowed to replace one.
inline bool cache_permission_probe(FILE* log, const std::string& directory, mode_t mode = 0600) {
    const int saved = errno;
    const auto stamp = MonotonicClock::now().time_since_epoch().count();
    const std::string source = directory + "/.cordial-probe-" + std::to_string(stamp);
    const std::string target = source + ".renamed";
    const char payload[] = "Robdux cache probe";
    char readback[sizeof(payload)]{};
    auto check = [&](const char* op, long result, long expected) {
        int error = result < 0 ? errno : 0;
        std::fprintf(log,"CACHE_PROBE op=%s result=%ld error=%d\n",op,result,error);
        return result == expected;
    };
    int fd = ::open(source.c_str(),O_WRONLY|O_CREAT|O_EXCL,mode);
    bool owns_source = fd >= 0, owns_target = false;
    bool ok = check("create",owns_source ? 0 : -1,0);
    if (owns_source) {
        // Use the same adapter and request size as the memory-profile client.
        // The file is exclusive to this probe and is removed below.
        auto allocators=cordial::descriptor_symbols();
        auto allocate=reinterpret_cast<int(*)(int,off_t,off_t)>(allocators.at("posix_fallocate"));
        const int allocation_error=allocate(fd,0,102400);
        std::fprintf(log,"CACHE_PROBE op=posix_fallocate bytes=102400 android_error=%d\n",allocation_error);
        ok = check("write",::write(fd,payload,sizeof(payload)),sizeof(payload));
        ok = check("close-write",::close(fd),0) && ok;
    }
    if (ok) {
        fd = ::open(target.c_str(),O_WRONLY|O_CREAT|O_EXCL,mode);
        owns_target = fd >= 0;
        ok = check("reserve-target",owns_target ? 0 : -1,0);
        if (owns_target) ok = check("close-target",::close(fd),0);
    }
    if (ok) {
        ok = check("rename",::rename(source.c_str(),target.c_str()),0);
        owns_source = !ok;
    }
    if (ok) {
        fd = ::open(target.c_str(),O_RDONLY);
        ok = check("reopen",fd >= 0 ? 0 : -1,0);
        if (fd >= 0) {
            ok = check("read",::read(fd,readback,sizeof(readback)),sizeof(payload));
            ok = check("close-read",::close(fd),0) && ok;
            ok = ok && !std::memcmp(payload,readback,sizeof(payload));
        }
    }
    if (owns_source) ok = check("unlink-source",::unlink(source.c_str()),0) && ok;
    if (owns_target) ok = check("unlink-target",::unlink(target.c_str()),0) && ok;
    std::fprintf(log,"CACHE_PROBE finished=%s\n",ok ? "pass" : "fail");
    std::fflush(log);
    errno = saved;
    return ok;
}
}
