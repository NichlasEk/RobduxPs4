#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <netdb.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
extern "C" int cordial_native_network_ready();
#ifndef CORDIAL_ORBIS
static bool constant,tracking,system_error;
static int budget,native_frees,live_count;
static void* live[64];
extern "C" void* __real_malloc(size_t);
extern "C" void* __real_calloc(size_t,size_t);
extern "C" void __real_free(void*);
extern "C" void __real_freeaddrinfo(addrinfo*);
static bool fail_allocation(){if(!tracking)return false;if(budget--==0){errno=ENOMEM;return true;}return false;}
static void* remember(void* p){if(tracking&&p){if(live_count==64)std::abort();live[live_count++]=p;}return p;}
extern "C" void* __wrap_malloc(size_t n){return fail_allocation()?nullptr:remember(__real_malloc(n));}
extern "C" void* __wrap_calloc(size_t n,size_t size){return fail_allocation()?nullptr:remember(__real_calloc(n,size));}
extern "C" void __wrap_free(void* p){
    if(tracking&&p)for(int i=0;i<live_count;++i)if(live[i]==p){live[i]=live[--live_count];break;}
    __real_free(p);
}
extern "C" void __wrap_freeaddrinfo(addrinfo* p){if(tracking)++native_frees;__real_freeaddrinfo(p);}
extern "C" int __real_getaddrinfo(const char*,const char*,const addrinfo*,addrinfo**);
extern "C" int __wrap_getaddrinfo(const char* name,const char* service,const addrinfo* hints,addrinfo** result){
    if(system_error){*result=nullptr;errno=EACCES;return EAI_SYSTEM;}
    if(constant)name="127.9.8.7";
    return __real_getaddrinfo(name,service,hints,result);
}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-addrinfo-probe.log","w");
#else
    FILE* output=stdout;
    constant=std::getenv("CORDIAL_ADDRINFO_NEGATIVE_CONSTANT")!=nullptr;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    std::fprintf(output,"BEGIN native SDK socket creation flags\n");
    if(!cordial_native_network_ready())return 1;
    int flagged=::socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if(flagged<0||!(::fcntl(flagged,F_GETFD)&FD_CLOEXEC)||!(::fcntl(flagged,F_GETFL)&O_NONBLOCK)){
        std::fprintf(output,"FAIL native socket flags fd=%d errno=%d\n",flagged,errno);return 1;}
    char byte;errno=0;ssize_t got=::recvfrom(flagged,&byte,1,0,nullptr,nullptr);
    if(got!=-1||errno!=EAGAIN){std::fprintf(output,"FAIL native nonblocking socket got=%lld errno=%d\n",static_cast<long long>(got),errno);return 1;}
    ::close(flagged);errno=0;
#ifdef CORDIAL_ORBIS
    const int invalid_type_error=EPROTONOSUPPORT;
#else
    const int invalid_type_error=EINVAL;
#endif
    if(::socket(AF_INET,0x7fffffff,0)!=-1||errno!=invalid_type_error){std::fprintf(output,"FAIL native invalid socket type errno=%d\n",errno);return 1;}
    std::fprintf(output,"PASS native SDK socket creation flags/nonblocking/invalid type\n");
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_addrinfo_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL addrinfo load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_addrinfo_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android addrinfo result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    auto* families=static_cast<int*>(linker::dlsym(guest,"cordial_addrinfo_configured_families"));
    std::fprintf(output,"Native AI_ADDRCONFIG returned family mask=%d\n",families?*families:-1);
    if(result||!isolated||linker::dlclose(guest))return 1;
#ifndef CORDIAL_ORBIS
    auto symbols=cordial::libc_symbols();
    auto lookup=reinterpret_cast<int(*)(const char*,const char*,const void*,void**)>(symbols.at("getaddrinfo"));
    auto release=reinterpret_cast<void(*)(void*)>(symbols.at("freeaddrinfo"));
    auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));
    int hints[12]{};hints[0]=AI_CANONNAME|AI_NUMERICHOST;hints[1]=2;
    bool completed=false;int failures=0;
    for(int n=0;n<8&&!completed;++n){
        budget=n;live_count=0;native_frees=0;tracking=true;errno=1234;*guest_errno()=77;
        void* answer=reinterpret_cast<void*>(1);int rc=lookup("127.2.3.4","4567",hints,&answer);
        bool valid=errno==1234&&*guest_errno()==77&&native_frees==1;
        if(rc==6){++failures;valid=valid&&!answer&&!live_count;}
        else if(!rc){valid=valid&&answer&&live_count>=2;release(answer);valid=valid&&!live_count;completed=true;}
        else valid=false;
        tracking=false;if(!valid){std::fprintf(output,"FAIL allocation budget=%d rc=%d live=%d native_frees=%d\n",n,rc,live_count,native_frees);return 1;}
    }
    if(!completed||failures<2)return 1;
    system_error=true;errno=1234;*guest_errno()=77;void* answer=reinterpret_cast<void*>(1);
    int rc=lookup("127.2.3.4","4567",hints,&answer);system_error=false;
    if(rc!=11||answer||*guest_errno()!=13||errno!=1234)return 1;
    std::fprintf(output,"PASS host %d allocation failures cleaned; native lists freed; EAI_SYSTEM errno translated\n",failures);
#endif
    std::fprintf(output,"PASS Android addrinfo owned lists/IPv4/IPv6/DNS/nameinfo/bounds/errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
