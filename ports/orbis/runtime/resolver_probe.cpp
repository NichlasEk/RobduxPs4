#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <netdb.h>
#include <cstring>
#include <cstdlib>
#ifndef CORDIAL_ORBIS
static int injection, grows;
extern "C" int __real_gethostbyname_r(const char*,hostent*,char*,size_t,hostent**,int*);
extern "C" int __wrap_gethostbyname_r(const char* name,hostent* entry,char* buffer,size_t size,hostent** result,int* error){
    if(injection==3)name="127.2.3.4";
    if(injection==1&&size<8192){++grows;*result=nullptr;*error=NETDB_INTERNAL;return ERANGE;}
    if(injection==2){*result=nullptr;*error=NETDB_INTERNAL;return EIO;}
    return __real_gethostbyname_r(name,entry,buffer,size,result,error);
}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-resolver-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_resolver_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL resolver load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_resolver_test"));
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_RESOLVER_NEGATIVE_CONSTANT"))injection=3;
#endif
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android resolver result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
#ifndef CORDIAL_ORBIS
    auto symbols=cordial::libc_symbols();
    auto lookup=reinterpret_cast<hostent*(*)(const char*)>(symbols.at("gethostbyname"));
    auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));
    auto host_error=reinterpret_cast<int*(*)()>(symbols.at("__get_h_errno"));
    injection=1;*guest_errno()=77;errno=1234;
    hostent* answer=lookup("127.2.3.4");const unsigned char expected[]={127,2,3,4};
    if(!answer||grows!=3||std::memcmp(answer->h_addr_list[0],expected,4)||*guest_errno()!=77||errno!=1234)return 1;
    injection=2;answer=lookup("127.2.3.4");
    if(answer||*host_error()!=NETDB_INTERNAL||*guest_errno()!=5||errno!=1234)return 1;
    injection=0;
    if(!lookup("127.2.3.4"))return 1;
    std::fprintf(output,"PASS host ERANGE growth and internal-error translation\n");
#endif
    std::fprintf(output,"PASS Android resolver IPv4/numeric/DNS/NXDOMAIN/four thread results and h_errno\n");
    if(output!=stdout)std::fclose(output);return 0;
}
