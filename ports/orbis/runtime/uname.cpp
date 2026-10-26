#include "uname.h"
#include "providers.h"
#include "error.h"
#include <cerrno>
#include <cstring>
#include <sys/utsname.h>
extern "C" int* cordial_guest_errno();
#ifdef CORDIAL_ORBIS
extern "C" int uname_sysctl(const char*,void*,size_t*,const void*,size_t) __asm__("sysctlbyname");
extern "C" int* uname_kernel_errno() __asm__("__error");
#endif
namespace {
int read_identity(cordial::UnameFields* out){
#ifdef CORDIAL_ORBIS
    const char* keys[]={"kern.ostype","kern.hostname","kern.osrelease","kern.version","hw.machine","kern.domainname"};
    int* cell=uname_kernel_errno();if(!cell)return 38;
    int saved=*cell,error=0;
    for(unsigned i=0;i<6;++i){
        *cell=0;
        if(uname_sysctl(keys[i],out->fields[i],&out->sizes[i],nullptr,0)){
            error=cordial::guest_error(*cell?*cell:EIO,false);break;
        }
    }
    *cell=saved;return error;
#else
    struct utsname native{};
    if(::uname(&native))return cordial::guest_error(errno,false);
    const char* fields[]={native.sysname,native.nodename,native.release,native.version,native.machine,native.domainname};
    for(unsigned i=0;i<6;++i){
        size_t bytes=strnlen(fields[i],sizeof(native.sysname));
        if(bytes==sizeof(native.sysname))return 5;
        out->sizes[i]=bytes+1;std::memcpy(out->fields[i],fields[i],bytes+1);
    }
    return 0;
#endif
}
int guest_uname(cordial::AndroidUtsname* out){return cordial::guest_uname_from(out,read_identity);}
}
namespace cordial {
int guest_uname_from(AndroidUtsname* out,UnameReader reader){
    static_assert(sizeof(AndroidUtsname)==390 && alignof(AndroidUtsname)==1,"Android utsname ABI");
    const int saved=errno;
    UnameFields native;std::memset(&native,0xff,sizeof(native));
    for(auto& size:native.sizes)size=1024;
    int error=out?reader(&native):14;
    AndroidUtsname result{};
    for(unsigned i=0;i<6 && !error;++i){
        size_t bytes=native.sizes[i];
        // Reject partial/malformed output and unavailable success-without-output
        // imports. Native information is never replaced with an invented kernel.
        if(!bytes || bytes>1024 || std::memchr(native.fields[i],0,bytes)!=native.fields[i]+bytes-1){error=5;break;}
        size_t count=bytes-1;if(count>64)count=64;
        std::memcpy(result.fields[i],native.fields[i],count);
    }
    if(error)*cordial_guest_errno()=error;
    else std::memcpy(out,&result,sizeof(result));
    errno=saved;return error?-1:0;
}
Symbols uname_symbols(){return {{"uname",reinterpret_cast<void*>(&guest_uname)}};}
}
