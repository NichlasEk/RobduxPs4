#include "providers.h"
#include "finalizer_trace.h"
#include "abort_message.h"
#include <atomic>
#include <cstring>
#include <cerrno>
#include <unistd.h>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <cstdlib>
#include <cstdio>
#include <mutex>
#include <new>
#include <vector>
extern "C" int* cordial_guest_errno();
namespace {
std::atomic<char*> saved_abort_message{nullptr};
std::atomic<FILE*> finalizer_trace{nullptr};
std::atomic<unsigned long> finalizer_sequence{0};
static_assert(std::atomic<char*>::is_always_lock_free,"Crash diagnostic publication must not require a lock");
void set_abort_message(const char* message){
    const int saved=errno;
    if(!saved_abort_message.load(std::memory_order_acquire)){
        if(!message)message="(null)";
        size_t length=std::strlen(message);
        if(length<SIZE_MAX){
            char* copy=static_cast<char*>(std::malloc(length+1));
            if(copy){
                std::memcpy(copy,message,length+1);
                char* expected=nullptr;
                // Keep the first successfully published explanation. Retain it
                // until process exit so fatal readers never need a mutex.
                if(!saved_abort_message.compare_exchange_strong(expected,copy,std::memory_order_acq_rel,std::memory_order_acquire))std::free(copy);
            }
        }
    }
    errno=saved;
}
[[noreturn]] void abort_with_message(){cordial::write_abort_message(stderr);std::abort();}
struct Entry {void (*function)(void*);void* argument;void* dso;};
struct ForkEntry {void (*prepare)();void (*parent)();void (*child)();void* dso;uint64_t id;};
struct Registry {
    std::recursive_mutex mutex;
    std::vector<Entry> entries;
    std::vector<ForkEntry> forks;
    uint64_t next_fork_id=0;
    bool exit_hook=false;
};
Registry& registry(){static Registry value;return value;}
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
void finalize(void* dso);
void process_exit(){
    finalize(nullptr);
    if(auto* out=finalizer_trace.load()){
        std::fprintf(out,"END guest process finalizers\n");std::fflush(out);
    }
}
int register_finalizer(void (*function)(void*),void* argument,void* dso) {
    NativeError error;
    // Bionic permits a null callback and skips it during finalisation.
    if(!function)return 0;
    try {
        auto& state=registry();std::lock_guard<std::recursive_mutex> lock(state.mutex);
        if(!state.exit_hook){
            if(std::atexit(process_exit)){*cordial_guest_errno()=12;return -1;}
            // registry() was constructed first, so this hook runs before its
            // native C++ destructor. Guest entries never enter native __cxa ABI.
            state.exit_hook=true;
        }
        state.entries.push_back({function,argument,dso});return 0;
    }catch(const std::bad_alloc&){*cordial_guest_errno()=12;return -1;}
}
void finalize(void* dso) {
    NativeError error;auto& state=registry();
    for(;;){
        Entry next{};
        {
            std::lock_guard<std::recursive_mutex> lock(state.mutex);
            for(size_t i=state.entries.size();i;--i){
                if(dso&&state.entries[i-1].dso!=dso)continue;
                next=state.entries[i-1];state.entries.erase(state.entries.begin()+i-1);break;
            }
        }
        if(!next.function)break;
        // Consume before the call and release the lock: destructors can register
        // more work or re-enter finalize, including from another thread.
        auto* out=finalizer_trace.load();
        const auto sequence=out?++finalizer_sequence:0;
        if(out){std::fprintf(out,"BEGIN guest finalizer id=%lu callback=%p dso=%p\n",sequence,reinterpret_cast<void*>(next.function),next.dso);std::fflush(out);}
        next.function(next.argument);
        if(out){std::fprintf(out,"END guest finalizer id=%lu\n",sequence);std::fflush(out);}
    }
    // Bionic removes atfork registrations only for a non-null DSO. Global
    // finalization alone does not unload libraries or remove their handlers.
    if(dso){
        std::lock_guard<std::recursive_mutex> lock(state.mutex);
        auto& list=state.forks;
        list.erase(std::remove_if(list.begin(),list.end(),
            [dso](const ForkEntry& e){return e.dso==dso;}),list.end());
    }
}
int register_atfork(void (*prepare)(),void (*parent)(),void (*child)(),void* dso) {
    NativeError error;
    try {
        auto& state=registry();std::lock_guard<std::recursive_mutex> lock(state.mutex);
        if(state.next_fork_id==std::numeric_limits<uint64_t>::max())return 12;
        state.forks.push_back({prepare,parent,child,dso,state.next_fork_id+1});
        ++state.next_fork_id;
        return 0;
    }catch(const std::bad_alloc&){return 12;} // pthread-style error, not errno.
}
[[noreturn]] void assertion(const char* file,int line,const char* expression){
    std::fprintf(stderr,"Cordial: %s:%d: assertion %s failed\n",file?file:"(unknown)",line,expression?expression:"(unknown)");
    abort_with_message();
}
[[noreturn]] void assertion2(const char* file,int line,const char* function,const char* expression){
    std::fprintf(stderr,"Cordial: %s:%d: %s: assertion %s failed\n",file?file:"(unknown)",line,function?function:"(unknown)",expression?expression:"(unknown)");
    abort_with_message();
}
int unavailable_system(const char* command) {
    NativeError error;
    // No shell/process backend is attached to this Android runtime. A query
    // reports that fact; a command must fail without invoking fork callbacks.
    if(!command)return 0;
    *cordial_guest_errno()=38;return -1;
}
int unavailable_execve(const char*,char* const*,char* const*) {
    NativeError error;
    // No Android executable/process-replacement backend is attached. A native
    // exec cannot load Android's interpreter or reconstruct this guest runtime.
    // Fail before touching arguments/environment or invoking lifecycle callbacks.
    *cordial_guest_errno()=38;return -1;
}
int unavailable_execv(const char* path,char* const* arguments) {
    return unavailable_execve(path,arguments,nullptr);
}
int unavailable_fork() {
    NativeError error;
    auto& state=registry();std::lock_guard<std::recursive_mutex> lock(state.mutex);
    const uint64_t last=state.next_fork_id;
    // Stable IDs let callbacks register or finalize a DSO without invalidating
    // an iterator. Registrations made during this attempt belong to the next.
    uint64_t cursor=last;
    while(cursor){
        void (*call)()=nullptr;uint64_t selected=0;
        for(const auto& e:state.forks)if(e.id<=cursor&&e.id>selected){selected=e.id;call=e.prepare;}
        if(!selected)break;
        cursor=selected-1;
        if(call)call();
    }
    // No verified native process-cloning backend exists. Never call the SDK's
    // rfork_thread route with an assumed ABI, and never return a fake child PID.
    // Like Bionic's failed fork path, run parent handlers but no child handler.
    *cordial_guest_errno()=38;
    cursor=0;
    for(;;){
        void (*call)()=nullptr;uint64_t selected=0;
        for(const auto& e:state.forks)if(e.id>cursor&&e.id<=last&&(!selected||e.id<selected)){selected=e.id;call=e.parent;}
        if(!selected)break;
        cursor=selected;
        if(call)call();
    }
    *cordial_guest_errno()=38;
    return -1;
}
}
namespace cordial {
void set_finalizer_trace(FILE* stream){finalizer_trace.store(stream);}
const char* abort_message(){return saved_abort_message.load(std::memory_order_acquire);}
void write_abort_message(FILE* output){
    const int saved=errno;
    if(const char* message=abort_message()){
        std::fputs("Cordial abort message: ",output);std::fputs(message,output);std::fputc('\n',output);std::fflush(output);
    }
    errno=saved;
}
Symbols finalizer_symbols(){return {
    {"__cxa_atexit",reinterpret_cast<void*>(&register_finalizer)},
    {"__cxa_finalize",reinterpret_cast<void*>(&finalize)},
    {"__register_atfork",reinterpret_cast<void*>(&register_atfork)},
    {"fork",reinterpret_cast<void*>(&unavailable_fork)},
    {"execv",reinterpret_cast<void*>(&unavailable_execv)},
    {"execve",reinterpret_cast<void*>(&unavailable_execve)},
    {"system",reinterpret_cast<void*>(&unavailable_system)},
    {"exit",reinterpret_cast<void*>(&std::exit)},
    {"_exit",reinterpret_cast<void*>(&::_exit)},
    {"_Exit",reinterpret_cast<void*>(&::_exit)},
    {"android_set_abort_message",reinterpret_cast<void*>(&set_abort_message)},
    {"abort",reinterpret_cast<void*>(&abort_with_message)},
    {"__assert",reinterpret_cast<void*>(&assertion)},
    {"__assert2",reinterpret_cast<void*>(&assertion2)}
};}
}
