#include "providers.h"
#include <cerrno>
#include <cstdlib>
#include <mutex>
#include <new>
#include <vector>
extern "C" int* cordial_guest_errno();
namespace {
struct Entry {void (*function)(void*);void* argument;void* dso;};
struct Registry {std::mutex mutex;std::vector<Entry> entries;bool exit_hook=false;};
Registry& registry(){static Registry value;return value;}
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
void finalize(void* dso);
void process_exit(){finalize(nullptr);}
int register_finalizer(void (*function)(void*),void* argument,void* dso) {
    NativeError error;
    // Bionic permits a null callback and skips it during finalisation.
    if(!function)return 0;
    try {
        auto& state=registry();std::lock_guard<std::mutex> lock(state.mutex);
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
            std::lock_guard<std::mutex> lock(state.mutex);
            for(size_t i=state.entries.size();i;--i){
                if(dso&&state.entries[i-1].dso!=dso)continue;
                next=state.entries[i-1];state.entries.erase(state.entries.begin()+i-1);break;
            }
        }
        if(!next.function)return;
        // Consume before the call and release the lock: destructors can register
        // more work or re-enter finalize, including from another thread.
        next.function(next.argument);
    }
}
}
namespace cordial {
Symbols finalizer_symbols(){return {
    {"__cxa_atexit",reinterpret_cast<void*>(&register_finalizer)},
    {"__cxa_finalize",reinterpret_cast<void*>(&finalize)}
};}
}
