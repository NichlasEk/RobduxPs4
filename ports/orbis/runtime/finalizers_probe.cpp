#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <mutex>
#include <vector>
#include <initializer_list>
static FILE* output;
static std::mutex event_mutex;
static std::vector<int> events;
static bool exit_checked=false;
static void event(int value) {
    std::lock_guard<std::mutex> lock(event_mutex);
    if(exit_checked){std::fprintf(output,"FAIL destructor after exit checkpoint\n");std::fflush(output);std::_Exit(1);}
    events.push_back(value);
}
static bool expect(std::initializer_list<int> values){return events==std::vector<int>(values);}
static void exit_checkpoint(void*) {
    if(!expect({111,112,12,11})){
        std::fprintf(output,"FAIL native exit finalizer order/count\n");std::fflush(output);std::_Exit(1);
    }
    exit_checked=true;
    std::fprintf(output,"PASS Android C++ finalizers DSO/LIFO/reentry/threads/dlclose/reload/native exit\n");
    std::fflush(output);
}
#define CHECK(x) do{if(!(x)){std::fprintf(output,"FAIL finalizers line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char** argv) {
#ifdef CORDIAL_ORBIS
    output=std::fopen("/data/cordial-finalizers-probe.log","w");
#else
    output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    const char* a=argc>1?argv[1]:"/app0/libcordial_finalizers_a.so";
    const char* b=argc>2?argv[2]:"/app0/libcordial_finalizers_b.so";
    linker::init();auto symbols=cordial::libc_symbols();
    symbols.emplace("cordial_finalizer_event",reinterpret_cast<void*>(&event));
    linker::load_library("libc.so",symbols);
    void* first=linker::dlopen(a,2);if(!first){std::fprintf(output,"FAIL C++ load %s\n",linker::dlerror());return 1;}
    void* retained=linker::dlopen(a,2);void* other=linker::dlopen(b,2);
    CHECK(retained&&other&&expect({111,112,121,122}));
    auto manual=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_manual_test"));
    auto threads=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_threads_test"));
    errno=1234;int result=manual?manual():-1;
    if(result){std::fprintf(output,"FAIL manual finalizers %d\n",result);return 1;}
    CHECK(errno==1234);
    result=threads?threads():-1;
    if(result){std::fprintf(output,"FAIL concurrent finalizers %d\n",result);return 1;}
    CHECK(errno==1234&&expect({111,112,121,122}));
    CHECK(linker::dlclose(first)==0&&expect({111,112,121,122}));
    CHECK(linker::dlclose(retained)==0&&expect({111,112,121,122,12,11}));
    CHECK(linker::dlclose(other)==0&&expect({111,112,121,122,12,11,22,21}));
    std::fprintf(output,"PASS NDK CRT constructors/DSO finalizers/refcounts and callback reentry\n");
    events.clear();first=linker::dlopen(a,2);other=linker::dlopen(b,2);
    CHECK(first&&other&&expect({111,112,121,122}));
    auto global=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_register_global"));
    auto all=reinterpret_cast<void(*)()>(linker::dlsym(first,"cordial_finalizer_all"));
    CHECK(global&&all&&global()==0);errno=1234;all();CHECK(errno==1234);
    CHECK(expect({111,112,121,122,90,22,21,12,11}));
    all();CHECK(expect({111,112,121,122,90,22,21,12,11}));
    CHECK(linker::dlclose(first)==0&&linker::dlclose(other)==0);
    CHECK(expect({111,112,121,122,90,22,21,12,11}));
    std::fprintf(output,"PASS null-DSO global finalization and no duplicate callbacks on dlclose\n");
    events.clear();
    auto add=reinterpret_cast<int(*)(void(*)(void*),void*,void*)>(symbols.at("__cxa_atexit"));
    CHECK(add(exit_checkpoint,nullptr,nullptr)==0);
    CHECK(linker::dlopen(a,2)&&expect({111,112}));
    std::fprintf(output,"BEGIN native exit with one live Android C++ library\n");
    // Keep the guest library and log alive. Only the actual native exit hook
    // may print the final PASS, after its guest destructors have run.
    return 0;
}
