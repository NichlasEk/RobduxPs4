#include "providers.h"
#include "finalizer_trace.h"
#include "abort_message.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <vector>
#include <initializer_list>
extern "C" int* cordial_guest_errno();
static bool fail_message_allocation;
extern "C" void* __real_malloc(size_t);
extern "C" void* __wrap_malloc(size_t size){
    if(fail_message_allocation){errno=ENOMEM;return nullptr;}
    return __real_malloc(size);
}
static FILE* output;
static std::mutex event_mutex;
static std::vector<int> events;
static bool exit_checked=false;
static bool immediate_mode=false;
static void forbidden_exit() { std::fprintf(output,"FAIL immediate exit ran native finalizer\n"); }
static void event(int value) {
    std::lock_guard<std::mutex> lock(event_mutex);
    if(exit_checked){std::fprintf(output,"FAIL destructor after exit checkpoint\n");std::fflush(output);std::_Exit(1);}
    if(immediate_mode) std::fprintf(output,"FAIL immediate exit ran guest finalizer %d\n",value);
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
static bool check_failed_fork(const cordial::Symbols& symbols,std::initializer_list<int> callbacks) {
    auto before=events;
    auto expected=before;expected.insert(expected.end(),callbacks.begin(),callbacks.end());
    auto call=reinterpret_cast<int(*)()>(symbols.at("fork"));
    *cordial_guest_errno()=77;errno=1234;
    int result=call();
    bool ok=result==-1&&*cordial_guest_errno()==38&&errno==1234&&events==expected;
    if(ok)events=before;
    return ok;
}
#define CHECK(x) do{if(!(x)){std::fprintf(output,"FAIL finalizers line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char** argv) {
#ifdef CORDIAL_ORBIS
    output=std::fopen("/data/cordial-finalizers-probe.log","w");
#else
    output=stdout;
#endif
    if(!output)return 1;
    cordial::set_finalizer_trace(output);std::setvbuf(output,nullptr,_IONBF,0);
    const char* a=argc>1?argv[1]:"/app0/libcordial_finalizers_a.so";
    const char* b=argc>2?argv[2]:"/app0/libcordial_finalizers_b.so";
    bool immediate=argc>3&&!std::strcmp(argv[3],"--immediate-exit");
    int status=argc>4?std::atoi(argv[4]):37;
    bool control=std::getenv("CORDIAL_EXIT_FINALIZERS")!=nullptr;
#ifdef CORDIAL_ORBIS
    if(FILE* mode=std::fopen("/app0/immediate-exit","r")) {
        immediate=true; int c=0; std::fscanf(mode,"%d %d",&status,&c);control=c;std::fclose(mode);
    }
#endif
    linker::init();auto symbols=cordial::libc_symbols();
    CHECK(symbols.at("_Exit")==symbols.at("_exit"));
    if(control) symbols["_Exit"]=symbols.at("exit");
    symbols.emplace("cordial_probe_abort_message",reinterpret_cast<void*>(&cordial::abort_message));
    symbols.emplace("cordial_finalizer_event",reinterpret_cast<void*>(&event));
    linker::load_library("libc.so",symbols);
    void* first=linker::dlopen(a,2);if(!first){std::fprintf(output,"FAIL C++ load %s\n",linker::dlerror());return 1;}
    if(immediate) {
        auto terminate=reinterpret_cast<void(*)(int)>(linker::dlsym(first,"cordial_immediate_exit"));
        CHECK(terminate && expect({111,112}));
        CHECK(std::atexit(forbidden_exit)==0);
        // Keep bytes in an explicit userspace buffer. The observer must find
        // an empty file after _Exit, and flushed bytes under the exit control.
#ifdef CORDIAL_ORBIS
        const char* buffered_path="/data/cordial-unflushed.txt";
#else
        const char* buffered_path=std::getenv("CORDIAL_EXIT_BUFFER");
#endif
        CHECK(buffered_path);
        FILE* buffered=std::fopen(buffered_path,"w");CHECK(buffered);
        static char storage[4096];CHECK(std::setvbuf(buffered,storage,_IOFBF,sizeof(storage))==0);
        CHECK(std::fputs("unflushed",buffered)>=0);
        immediate_mode=true;
        std::fprintf(output,"BEGIN Android immediate exit status=%d\n",status);
        terminate(status);
        std::fprintf(output,"FAIL immediate exit returned\n");return 1;
    }
    if(argc>3&&!std::strcmp(argv[3],"--abort")){
        auto fatal=reinterpret_cast<void(*)(int)>(linker::dlsym(first,"cordial_abort_test"));
        if(!fatal)return 1;
        std::fprintf(output,"BEGIN Android abort\n");fatal(argc>4?std::atoi(argv[4]):0);
        std::fprintf(output,"FAIL Android abort returned\n");return 1;
    }
    auto set_message=reinterpret_cast<void(*)(const char*)>(symbols.at("android_set_abort_message"));
    CHECK(!cordial::abort_message());errno=1234;*cordial_guest_errno()=77;
    fail_message_allocation=true;set_message("allocation must fail");fail_message_allocation=false;
    CHECK(!cordial::abort_message()&&errno==1234&&*cordial_guest_errno()==77);
    auto message_test=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_abort_message_test"));
    errno=1234;int message_result=message_test?message_test():-1;
    if(message_result||errno!=1234){std::fprintf(output,"FAIL abort message fixture=%d\n",message_result);return 1;}
#ifdef CORDIAL_ORBIS
    FILE* message_file=std::fopen("/data/cordial-abort-message.txt","w+");
#else
    FILE* message_file=std::tmpfile();
#endif
    CHECK(message_file);cordial::write_abort_message(message_file);std::rewind(message_file);
    char readback[8256]{};size_t bytes=std::fread(readback,1,sizeof(readback)-1,message_file);std::fclose(message_file);
    const char* prefix="Cordial abort message: ";size_t prefix_size=std::strlen(prefix);
    CHECK(bytes==prefix_size+8193&&!std::memcmp(readback,prefix,prefix_size));
    CHECK(!std::memcmp(readback+prefix_size,cordial::abort_message(),8192)&&readback[bytes-1]=='\n');
    std::fprintf(output,"PASS abort message allocation failure/retry/copy/first-writer/four workers/8192-byte diagnostic/errno\n");
    void* retained=linker::dlopen(a,2);void* other=linker::dlopen(b,2);
    CHECK(retained&&other&&expect({111,112,121,122}));
    CHECK(check_failed_fork(symbols,{320,310,410,420}));
    auto manual=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_manual_test"));
    auto threads=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_threads_test"));
    errno=1234;int result=manual?manual():-1;
    if(result){std::fprintf(output,"FAIL manual finalizers %d\n",result);return 1;}
    CHECK(errno==1234);
    result=threads?threads():-1;
    if(result){std::fprintf(output,"FAIL concurrent finalizers %d\n",result);return 1;}
    CHECK(errno==1234&&expect({111,112,121,122}));
    auto atfork_test=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_atfork_test"));
    errno=1234;result=atfork_test?atfork_test():-1;
    if(result){std::fprintf(output,"FAIL atfork mutation test %d\n",result);return 1;}
    std::fprintf(output,"PASS execv/execve unavailable without argument/environment mutation or fork callbacks\n");
    CHECK(errno==1234&&expect({111,112,121,122,320,310,410,420,320,310,410,420,320,310,410,420}));
    events.resize(4);

    CHECK(linker::dlclose(first)==0&&expect({111,112,121,122}));
    CHECK(check_failed_fork(symbols,{320,310,410,420}));
    CHECK(linker::dlclose(retained)==0&&expect({111,112,121,122,12,11}));
    CHECK(check_failed_fork(symbols,{320,420}));
    CHECK(linker::dlclose(other)==0&&expect({111,112,121,122,12,11,22,21}));
    CHECK(check_failed_fork(symbols,{}));
    std::fprintf(output,"PASS NDK CRT constructors/DSO finalizers/refcounts and callback reentry\n");
    events.clear();first=linker::dlopen(a,2);other=linker::dlopen(b,2);
    CHECK(first&&other&&expect({111,112,121,122}));
    auto global=reinterpret_cast<int(*)()>(linker::dlsym(first,"cordial_finalizer_register_global"));
    auto all=reinterpret_cast<void(*)()>(linker::dlsym(first,"cordial_finalizer_all"));
    CHECK(global&&all&&global()==0);errno=1234;all();CHECK(errno==1234);
    CHECK(expect({111,112,121,122,90,22,21,12,11}));
    all();CHECK(expect({111,112,121,122,90,22,21,12,11}));
    CHECK(check_failed_fork(symbols,{320,310,410,420}));
    CHECK(linker::dlclose(first)==0&&linker::dlclose(other)==0);
    CHECK(expect({111,112,121,122,90,22,21,12,11}));
    CHECK(check_failed_fork(symbols,{}));
    std::fprintf(output,"PASS atfork prepare/failed-fork/parent ordering, errno, DSO unload and reload; no child process\n");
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
