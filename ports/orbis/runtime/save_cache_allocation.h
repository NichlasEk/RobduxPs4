#pragma once
#include "save_cache.h"
#include "../linker/io.h"
#include "error.h"
#include "monotonic_clock.h"
#include <map>
#include <algorithm>
#include <mutex>
#include <unistd.h>
#include <fcntl.h>
namespace cordial::save_cache {
inline std::mutex handles_lock;
inline std::map<int,std::string> scratch_handles;
inline bool target(const std::string& path){
    if(root.empty())return false;
    const auto slash=path.rfind('/');
    if(slash==std::string::npos)return false;
    if(!mount.empty()){
        if(slash!=mount.size() || path.compare(0,slash,mount)!=0)return false;
    }else if(path.compare(0,slash,root)!=0 && path.compare(0,slash,root+"/appData/LocalStorage")!=0){
        return false;
    }
    return scratch_name(path.substr(slash+1));
}
inline int open_scratch(const std::string& path,int flags,mode_t mode){
    std::lock_guard<std::mutex> guard(handles_lock);
    int fd=::open(path.c_str(),flags,mode);
    if(fd>=0){
        // Guest stdio may close a descriptor through fclose. Always replace
        // its old slot when the OS reuses the number.
        scratch_handles.erase(fd);
        if((flags&O_TRUNC) && (flags&O_ACCMODE)==O_RDWR){
            for(auto i=scratch_handles.begin();i!=scratch_handles.end();){
                if(i->second==path)i=scratch_handles.erase(i);
                else ++i;
            }
            scratch_handles[fd]=path;
        }
    }
    return fd;
}
inline void forget(int fd){
    if(root.empty())return;
    std::lock_guard<std::mutex> guard(handles_lock);
    scratch_handles.erase(fd);
}
inline int allocate_fresh(int fd,off_t offset,off_t length,int unsupported){
    if(root.empty() || offset!=0 || length<=0 || length>104857600)return unsupported;
    std::lock_guard<std::mutex> guard(handles_lock);
    auto it=scratch_handles.find(fd);
    if(it==scratch_handles.end())return unsupported;
    auto path=it->second;
    scratch_handles.erase(it);
    struct stat initial{},destination{};
    if(cordial_loader_fstat(fd,&initial)<0 || initial.st_size!=0 || !S_ISREG(initial.st_mode))return unsupported;
    // Append through an independent open description, preserving the caller's
    // position and never replacing bytes that another writer already supplied.
    int writer=::open(path.c_str(),O_WRONLY|O_APPEND);
    if(writer<0)return cordial::guest_error(errno,false);
    int error=0;
    if(cordial_loader_fstat(writer,&destination)<0 || destination.st_size ||
       destination.st_dev!=initial.st_dev || destination.st_ino!=initial.st_ino)error=unsupported;
    static const char zero[65536]={};
    off_t done=0;
    auto start=MonotonicClock::now();
    while(!error && done<length){
        const size_t chunk=std::min<off_t>(sizeof(zero),length-done);
        ssize_t n=::write(writer,zero,chunk);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)error=cordial::guest_error(n?errno:EIO,false);
        else done+=n;
    }
    if(!error && ::fsync(writer)<0)error=cordial::guest_error(errno,false);
    if(!error && (cordial_loader_fstat(writer,&destination)<0 || destination.st_size!=length))error=unsupported;
    if(::close(writer)<0 && !error)error=cordial::guest_error(errno,false);
    auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(MonotonicClock::now()-start).count();
    static unsigned samples[2]{};
    bool profile=path.find("/_memProfStorage")!=std::string::npos;
    unsigned count=++samples[profile?0:1];
    if(count>4 && !error && (count&(count-1)))return error;
    std::fprintf(report,"SAVE_CACHE allocation=%s requested=%lld written=%lld error=%d ms=%lld count=%u\n",
        profile?"memory-profile":"app-cache",
        (long long)length,(long long)done,error,(long long)ms,count);
    std::fflush(report);
    return error;
}
}
