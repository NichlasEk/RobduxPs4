#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstring>
#include <cstdint>
#ifndef CORDIAL_ORBIS
#include <unistd.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <signal.h>
#endif
static int entropy_mode,entropy_calls,entropy_bad_size;
static size_t entropy_bytes;
#ifdef CORDIAL_ORBIS
extern "C" int __real_sceRandomGetRandomNumber(void*,size_t);
extern "C" int __wrap_sceRandomGetRandomNumber(void* buffer,size_t size){
#else
extern "C" int __real_getentropy(void*,size_t);
extern "C" int __wrap_getentropy(void* buffer,size_t size){
#endif
    if(entropy_mode){
        ++entropy_calls;if(!size||size>64)entropy_bad_size=1;
        if(entropy_mode==2)return -1;
        auto* p=static_cast<unsigned char*>(buffer);
        for(size_t i=0;i<size;++i)p[i]=static_cast<unsigned char>((entropy_bytes+i)*37+13);
        entropy_bytes+=size;errno=5678;return 0;
    }
#ifdef CORDIAL_ORBIS
    return __real_sceRandomGetRandomNumber(buffer,size);
#else
    return __real_getentropy(buffer,size);
#endif
}
static int entropy_control(int active){
    int calls=entropy_bad_size?-100:entropy_calls;
    entropy_mode=active;entropy_calls=entropy_bad_size=0;entropy_bytes=0;return active?0:calls;
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-random-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    symbols["cordial_probe_entropy_control"]=reinterpret_cast<void*>(&entropy_control);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_random_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL random load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_random_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android random result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated)return 1;
#ifndef CORDIAL_ORBIS
    auto fatal=reinterpret_cast<void(*)()>(linker::dlsym(guest,"cordial_entropy_failure"));
    pid_t child=fork();
    if(child==0){struct rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);entropy_control(2);if(fatal)fatal();_exit(101);}
    int status=0;if(child<0||waitpid(child,&status,0)!=child||!WIFSIGNALED(status)||WTERMSIG(status)!=SIGABRT)return 1;
    std::fprintf(output,"PASS entropy backend failure terminates with SIGABRT\n");
#endif
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS arc4random_buf native entropy/chunk boundaries/canaries/errno; controlled backend bytes match\n");
    std::fprintf(output,"PASS Android rand/random reference sequences, seed boundaries and four-thread shared state; native errno isolated\n");
    if(output!=stdout)std::fclose(output);return 0;
}
