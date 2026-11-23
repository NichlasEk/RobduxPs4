#include "app_start_trace.h"
#include "providers.h"
#include "error.h"
#include <cerrno>
#include <cstdint>
#include <cstdarg>
#include "futex.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/wait.h>
#ifndef CORDIAL_ORBIS
#include <sys/ptrace.h>
#include <sys/sysinfo.h>
#endif
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
struct Error {int saved=errno;Error(){errno=0;}~Error(){errno=saved;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
struct AndroidSysinfo {
    int64_t uptime;uint64_t loads[3];
    uint64_t totalram,freeram,sharedram,bufferram,totalswap,freeswap;
    uint16_t procs,pad;uint32_t reserved;
    uint64_t totalhigh,freehigh;uint32_t mem_unit,tail;
};
static_assert(sizeof(AndroidSysinfo)==112 && alignof(AndroidSysinfo)==8,"Android sysinfo ABI");
int guest_sysinfo(AndroidSysinfo* output){
    Error saved;
    if(!output)return fail(14);
#ifdef CORDIAL_ORBIS
    // Orbis direct-memory/process statistics cannot stand in for Linux whole-
    // system RAM, swap, load averages and task counts. No complete backend yet.
    {static std::atomic<unsigned> n{0};if(n.fetch_add(1,std::memory_order_relaxed)<8)if(FILE* out=cordial::boundary_trace_log.load(std::memory_order_acquire))cordial::diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=sysinfo caller=%p\n",cordial::boundary_elapsed_ms(),__builtin_return_address(0));}
    return fail(38);
#else
    struct sysinfo native{};
    if(::sysinfo(&native))return fail(cordial::guest_error(errno?errno:EIO,false));
    AndroidSysinfo result{};
    result.uptime=native.uptime;
    for(unsigned i=0;i<3;++i)result.loads[i]=native.loads[i];
    result.totalram=native.totalram;result.freeram=native.freeram;
    result.sharedram=native.sharedram;result.bufferram=native.bufferram;
    result.totalswap=native.totalswap;result.freeswap=native.freeswap;
    result.procs=native.procs;result.totalhigh=native.totalhigh;
    result.freehigh=native.freehigh;result.mem_unit=native.mem_unit;
    std::memcpy(output,&result,sizeof(result));return 0;
#endif
}
long guest_ptrace(int request,...){
    Error saved;
#ifdef CORDIAL_ORBIS
    // Android requests, registers and signal numbers are not the BSD ABI.
    // The pinned emulator only has an unresolved ptrace import stub. Until
    // a tracing backend exists, report unavailable without consuming varargs.
    {static std::atomic<unsigned> n{0};if(n.fetch_add(1,std::memory_order_relaxed)<8)if(FILE* out=cordial::boundary_trace_log.load(std::memory_order_acquire))cordial::diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=ptrace arg=%d caller=%p\n",cordial::boundary_elapsed_ms(),request,__builtin_return_address(0));}
    (void)request;return fail(38);
#else
    va_list args;va_start(args,request);
    pid_t pid=va_arg(args,pid_t);void* address=va_arg(args,void*);
    bool peek=request==PTRACE_PEEKUSER||request==PTRACE_PEEKTEXT||request==PTRACE_PEEKDATA;
    void* data=peek?nullptr:va_arg(args,void*);va_end(args);
    long result=::ptrace(static_cast<enum __ptrace_request>(request),pid,address,data);
    // A peek can legitimately return all bits set. Only errno makes it fail.
    if(result==-1 && errno)return fail(cordial::guest_error(errno,false));
    return result;
#endif
}
int guest_waitpid(int target,int* status,int options){
    Error saved;
    // Linux waitpid flags, including the clone/thread selectors. WEXITED and
    // WNOWAIT belong to waitid and must not be accepted here.
    constexpr unsigned allowed=1u|2u|8u|0x20000000u|0x40000000u|0x80000000u;
    if(static_cast<unsigned>(options)&~allowed)return fail(22);
#ifdef CORDIAL_ORBIS
    // The pinned emulator has no wait implementation. Calling its zero-return
    // import stub would fabricate a pending child for WNOHANG. Native child
    // ownership, BSD status/signal translation and waiting remain unverified.
    {static std::atomic<unsigned> n{0};if(n.fetch_add(1,std::memory_order_relaxed)<8)if(FILE* out=cordial::boundary_trace_log.load(std::memory_order_acquire))cordial::diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=waitpid arg=%d caller=%p\n",cordial::boundary_elapsed_ms(),target,__builtin_return_address(0));}
    (void)target;(void)status;return fail(38);
#else
    int native_status=0;
    pid_t result=::waitpid(target,status?&native_status:nullptr,options);
    if(result<0)return fail(cordial::guest_error(errno?errno:EIO,false));
    if(result>0 && status)*status=native_status; // Linux and Android wait ABI.
    return result;
#endif
}
int guest_gettid(){
    Error saved;
#ifdef CORDIAL_ORBIS
    return scePthreadGetthreadid();
#else
    return ::gettid();
#endif
}
int guest_setpriority(int which,uint32_t who,int priority){
    Error saved;if(which<0||which>2)return fail(22);
#ifdef CORDIAL_ORBIS
    // Android PRIO_PROCESS targets a Linux task/TID. BSD setpriority targets
    // a process. Orbis scope is INFERRED from BSD, not hardware-verified;
    // a matching native per-thread backend has not been established.
    // Do not substitute unrelated FIFO priorities or emulator metadata writes.
    (void)who;(void)priority;return fail(95);
#else
    int result=::setpriority(which,who,priority);
    if(result)return fail(cordial::guest_error(errno?errno:EIO,false));
    return result;
#endif
}
int guest_getpriority(int which,uint32_t who){
    Error saved;if(which<0||which>2)return fail(22);
#ifdef CORDIAL_ORBIS
    (void)who;return fail(95);
#else
    int result=::getpriority(which,who);
    // -1 is also a valid priority: errno, not the result alone, signals failure.
    if(errno)return fail(cordial::guest_error(errno,false));
    return result;
#endif
}
int guest_prctl(int option,...){
    Error saved;
    // Only Linux task-name operations have a verified native equivalent here.
    // Unknown/unsupported commands consume no variadic arguments.
    if(option!=15&&option!=16){
        if(FILE* out=cordial::boundary_trace_log.load(std::memory_order_acquire)){
            static std::atomic<int> seen_opts[16]{};
            static std::atomic<unsigned> seen_count{0};
            bool first=true;
            const unsigned cur=seen_count.load(std::memory_order_acquire);
            for(unsigned i=0;i<cur&&i<16;++i)if(seen_opts[i].load(std::memory_order_relaxed)==option){first=false;break;}
            if(first && cur<16){
                unsigned idx=seen_count.fetch_add(1,std::memory_order_acq_rel);
                if(idx<16){seen_opts[idx].store(option,std::memory_order_relaxed);cordial::diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=prctl arg=%d caller=%p\n",cordial::boundary_elapsed_ms(),option,__builtin_return_address(0));}
            }
        }
        return fail(22);
    }
    va_list args;va_start(args,option);void* pointer=va_arg(args,void*);va_end(args);
    if(!pointer)return fail(14);
    char name[33]{};int error=0;
    if(option==15){
        std::memcpy(name,pointer,strnlen(static_cast<const char*>(pointer),15));
#ifdef CORDIAL_ORBIS
        error=cordial::guest_error(scePthreadRename(scePthreadSelf(),name));
#else
        error=cordial::guest_error(::pthread_setname_np(::pthread_self(),name),false);
#endif
    }else{
#ifdef CORDIAL_ORBIS
        error=cordial::guest_error(scePthreadGetname(scePthreadSelf(),name));
#else
        error=cordial::guest_error(::pthread_getname_np(::pthread_self(),name,sizeof(name)),false);
#endif
        if(!error){char output[16]{};std::memcpy(output,name,strnlen(name,15));std::memcpy(pointer,output,sizeof(output));}
    }
    return error?fail(error):0;
}
long guest_syscall(long number,...){
    Error saved;
    // Linux x86-64 syscall numbers. Never forward them into the Orbis syscall
    // namespace, and never read nonexistent varargs for an unsupported number.
    switch(number){
    case 318:{
        va_list args;va_start(args,number);void* buffer=va_arg(args,void*);size_t length=va_arg(args,size_t);unsigned flags=va_arg(args,unsigned);
        va_end(args);return cordial::secure_random(buffer,length,flags);
    }
    case 202:{
        va_list args;va_start(args,number);auto* word=va_arg(args,uint32_t*);int op=va_arg(args,int);int value=va_arg(args,int);
        const int command=op&127;const cordial::FutexTime* timeout=nullptr;uint32_t mask=UINT32_MAX;
        if(command==0||command==9)timeout=va_arg(args,const cordial::FutexTime*);
        if(command==9||command==10){
            if(command==10)(void)va_arg(args,void*);
            (void)va_arg(args,void*);mask=va_arg(args,unsigned int);
        }
        va_end(args);return cordial::futex(word,op,value,timeout,mask);
    }
    case 39:return ::getpid();
    case 102:return ::getuid();
    case 107:return ::geteuid();
    case 110:return ::getppid();
    case 186:return guest_gettid();
    default:{
        static std::atomic<uint64_t> seen[8]{};
        static std::atomic<unsigned> out_of_range{0};
        bool report=false;
        if(number>=0&&number<512){uint64_t bit=uint64_t(1)<<(number%64);if(!(seen[number/64].fetch_or(bit)&bit))report=true;}
        else if(out_of_range.fetch_add(1,std::memory_order_relaxed)<16)report=true;
        if(report){
            std::fprintf(stderr,"UNSUPPORTED guest syscall number=%ld\n",number);
            if(FILE* out=cordial::boundary_trace_log.load(std::memory_order_acquire))
                cordial::diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=syscall nr=%ld caller=%p\n",cordial::boundary_elapsed_ms(),number,__builtin_return_address(0));
        }
        return fail(38);
    }
    }
}
}
namespace cordial {
Symbols process_control_symbols(){return {
    {"sysinfo",reinterpret_cast<void*>(&guest_sysinfo)},
    {"ptrace",reinterpret_cast<void*>(&guest_ptrace)},
    {"waitpid",reinterpret_cast<void*>(&guest_waitpid)},
    {"prctl",reinterpret_cast<void*>(&guest_prctl)},
    {"gettid",reinterpret_cast<void*>(&guest_gettid)},
    {"setpriority",reinterpret_cast<void*>(&guest_setpriority)},
    {"getpriority",reinterpret_cast<void*>(&guest_getpriority)},
    {"syscall",reinterpret_cast<void*>(&guest_syscall)}
};}
}
