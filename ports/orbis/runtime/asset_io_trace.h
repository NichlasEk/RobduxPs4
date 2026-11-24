#pragma once
#include <atomic>
#include "resource_event.h"
#include "save_cache.h"
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <ctime>

// Record path fingerprints only. The same package-relative spelling has the
// same fingerprint on both systems, and can be looked up against the manifest.
namespace cordial::asset_io {
struct Path {
    const char* area = "other";
    bool cache = false;
    uint64_t hash = 14695981039346656037ULL;
};
inline Path identify(const char* p) {
    Path name;
    if (!p) return name;
    constexpr char root[]="/data/robdux-weekend-activity-v2/cache/";
    name.cache=std::strncmp(p,root,sizeof(root)-1)==0;
    const auto& mount=save_cache::mount;
    if(!mount.empty() && !std::strncmp(p,mount.c_str(),mount.size()) && !std::strncmp(p+mount.size(),"/cache/",7)){
        // Keep path hashes comparable with the original /data activity cache.
        name.cache=true;name.area="data";
        for(char c:save_cache::root.substr(6)){name.hash^=static_cast<unsigned char>(c);name.hash*=1099511628211ULL;}
        p+=mount.size();
    }
    else if (!std::strncmp(p, "/app0/", 6)) { name.area = "package"; p += 6; }
    else if (!std::strncmp(p, "/data/", 6)) { name.area = "data"; p += 6; }
    while (*p && *p != '?' && *p != '#') {
        name.hash ^= static_cast<unsigned char>(*p++);
        name.hash *= 1099511628211ULL;
    }
    return name;
}
inline std::atomic<FILE*> output{nullptr};
inline std::mutex lock;
inline Path names[4096];
inline bool sampled[4096];
inline unsigned lines = 0;
inline void emit(FILE* log, const char* op, Path name, size_t wanted, long long got, int err, long long offset,const char* package_path="") {
    if (lines >= 32768) return;
    timespec now{};
#ifdef CORDIAL_ORBIS
    ::clock_gettime(4,&now);
#else
    ::clock_gettime(CLOCK_MONOTONIC,&now);
#endif
    std::fprintf(log, "at_ms=%lld op=%s area=%s path=%016llx requested=%zu result=%lld error=%d offset=%lld asset=%s\n",
                 (long long)now.tv_sec*1000+now.tv_nsec/1000000,op,name.area,(unsigned long long)name.hash,wanted,got,err,offset,package_path);
    if (++lines == 32768) std::fputs("trace limit reached\n",log);
    if ((lines & 31) == 0 || err) std::fflush(log);
}
inline void opened(const char* op, const char* path, int fd, int err) {
    FILE* log = output.load(std::memory_order_relaxed);
    if (!log) return;
    int saved = errno;
    {
        std::lock_guard<std::mutex> guard(lock);
        Path name = identify(path);
        if(name.cache && cordial_resource_event)
            cordial_resource_event(fd<0?CACHE_MISS:CACHE_OPEN,name.hash,0,err,nullptr,0);
        if (fd < 0) {
            const char* asset = "";
            if (path && !std::strncmp(path,"/app0/assets/",13) &&
                std::strspn(path,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/._- ") == std::strlen(path))
                asset = path + 6;
            emit(log,op,name,0,-1,err,-1,asset);
        }
        else if (fd < 4096){names[fd] = name;sampled[fd]=false;}
    }
    errno = saved;
}
inline std::atomic<FILE*> mutations{nullptr};
inline unsigned mutation_count = 0;
inline void mutation(const char* op,const char* from,const char* to,int result) {
    FILE* log = mutations.load(std::memory_order_relaxed);
    if (!log) return;
    int saved = errno;
    {
        std::lock_guard<std::mutex> guard(lock);
        if(to && cordial_resource_event){
            auto dest=identify(to);
            if(dest.cache)cordial_resource_event(CACHE_PUBLISH,dest.hash,identify(from).hash,result<0?saved:0,nullptr,0);
        }
        if (mutation_count < 65536) {
            constexpr char root[] = "/data/robdux-weekend-activity-v2/cache/";
            auto scope = [&](const char* path){
                if (!path) return "-";
                if (!std::strncmp(path,root,sizeof(root)-1) || identify(path).cache) return "cache";
                return identify(path).area;
            };
            std::fprintf(log,"op=%s from=%s:%016llx to=%s:%016llx result=%d error=%d\n",
                op,scope(from),(unsigned long long)identify(from).hash,scope(to),
                (unsigned long long)identify(to).hash,result,result<0?saved:0);
            if (++mutation_count == 65536) std::fputs("trace limit reached\n",log);
            if ((mutation_count%32)==0 || (result<0 && saved!=EEXIST)) std::fflush(log);
        }
    }
    errno = saved;
}
inline void first_read(int fd,const void* data,size_t size){
    if(!size || fd<0 || fd>=4096 || !cordial_resource_event || !output.load(std::memory_order_relaxed))return;
    int saved=errno;
    {
        std::lock_guard<std::mutex> guard(lock);
        if(names[fd].cache && !sampled[fd]){
            sampled[fd]=true;
            cordial_resource_event(CACHE_READ,names[fd].hash,size,0,data,size);
        }
    }
    errno=saved;
}
inline void forget(int fd) {
    if (!output.load(std::memory_order_relaxed) || fd < 0 || fd >= 4096) return;
    int saved = errno;
    { std::lock_guard<std::mutex> guard(lock); names[fd] = {}; }
    errno = saved;
}
inline void read_result(const char* op,int fd,size_t wanted,long long got,int err,long long offset=-1) {
    FILE* log = output.load(std::memory_order_relaxed);
    if (!log || (got >= 0 && static_cast<size_t>(got) >= wanted)) return;
    int saved = errno;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (fd >= 0 && fd < 4096 && names[fd].hash != Path{}.hash)
            emit(log,op,names[fd],wanted,got,err,offset);
    }
    errno = saved;
}
}
