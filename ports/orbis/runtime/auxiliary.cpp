#include "providers.h"
#include "pthread_abi.h"
#include "../vm.h"
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <unistd.h>
#include <cpuid.h>
#ifdef CORDIAL_ORBIS
extern "C" int native_aux_random(void*,size_t) __asm__("sceRandomGetRandomNumber");
#endif
extern "C" int* cordial_guest_errno();
namespace {
alignas(16) unsigned char random_bytes[16];
int32_t once;
unsigned long capabilities;
const char platform[]="x86_64";
void initialize(){
#ifdef CORDIAL_ORBIS
    if(native_aux_random(random_bytes,sizeof(random_bytes)))std::abort();
#else
    if(::getentropy(random_bytes,sizeof(random_bytes)))std::abort();
#endif
    unsigned a,b,c,d;
    if(!__get_cpuid(1,&a,&b,&c,&d))std::abort();
    // User-mode instruction capabilities supported by this x86-64 runtime:
    // FPU, TSC, CX8, CMOV, CLFLUSH, MMX, FXSR, SSE and SSE2. Do not advertise
    // Linux kernel facilities (e.g. SYSENTER) merely because CPUID lists them.
    constexpr unsigned supported=(1u<<0)|(1u<<4)|(1u<<8)|(1u<<15)|(1u<<19)|
        (1u<<23)|(1u<<24)|(1u<<25)|(1u<<26);
    capabilities=d&supported;
}
unsigned long auxiliary(unsigned long type){
    const int saved=errno;
    unsigned long value=0;
    switch(type){
    case 6:value=CORDIAL_ORBIS_PAGE_SIZE;break;
    case 11:value=::getuid();break;
    case 12:value=::geteuid();break;
    case 15:value=reinterpret_cast<uintptr_t>(platform);break;
    case 16:value=capabilities;break;
    // No Linux HWCAP2 kernel-enabled features are exposed by the guest ABI.
    case 26:value=0;break;
    case 25:value=reinterpret_cast<uintptr_t>(random_bytes);break;
    default:*cordial_guest_errno()=2;break;
    }
    errno=saved;return value;
}
}
namespace cordial {
Symbols auxiliary_symbols(){
    const int saved=errno;
    if(cordial_guest_once(&once,&initialize))std::abort();
    errno=saved;
    return {{"getauxval",reinterpret_cast<void*>(&auxiliary)}};
}
}
