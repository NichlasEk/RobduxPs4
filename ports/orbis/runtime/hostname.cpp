#include "providers.h"
#include "hostname.h"
#include "error.h"
#include <cerrno>
#include <cstring>
#include <sys/utsname.h>
extern "C" int* cordial_guest_errno();
#ifdef CORDIAL_ORBIS
extern "C" int native_sysctlbyname(const char*,void*,size_t*,const void*,size_t) __asm__("sysctlbyname");
extern "C" int* kernel_errno_location() __asm__("__error");
#endif
namespace {
int read_hostname(char* out,size_t* size){
#ifdef CORDIAL_ORBIS
    int* cell=kernel_errno_location();if(!cell)return 38;const int saved=*cell;*cell=0;
    int result=native_sysctlbyname("kern.hostname",out,size,nullptr,0);
    int failure=result?cordial::guest_error(*cell?*cell:EIO,false):0;
    *cell=saved;return failure;
#else
    utsname name{};
    if(::uname(&name))return cordial::guest_error(errno,false);
    size_t bytes=strnlen(name.nodename,sizeof(name.nodename));
    if(bytes==sizeof(name.nodename))return 5;
    if(++bytes>*size)return 36;
    std::memcpy(out,name.nodename,bytes);*size=bytes;return 0;
#endif
}
int guest_gethostname(char* out,size_t size){return cordial::guest_hostname_from(out,size,read_hostname);}
}
namespace cordial {
int guest_hostname_from(char* out,size_t size,HostnameReader reader){
    const int saved=errno;
    // A sentinel-filled buffer rejects success-without-output from unavailable
    // emulator imports. Never fabricate a hostname or expose uninitialised data.
    char name[256];std::memset(name,0xff,sizeof(name));size_t bytes=sizeof(name);
    int failure=reader(name,&bytes);
    if(!failure && (!bytes || bytes>sizeof(name) || std::memchr(name,0,bytes)!=name+bytes-1))failure=5;
    if(!failure && bytes>size)failure=36;
    if(!failure && !out)failure=14;
    if(failure)*cordial_guest_errno()=failure;
    else std::memcpy(out,name,bytes);
    errno=saved;return failure?-1:0;
}
Symbols hostname_symbols(){return {{"gethostname",reinterpret_cast<void*>(&guest_gethostname)}};}
}
