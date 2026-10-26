#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <climits>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-semaphores-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
#ifdef CORDIAL_ORBIS
    OrbisKernelSema native{};
    if(sceKernelCreateSema(&native,"cordial-overflow-control",ORBIS_KERNEL_SEMA_ATTR_TH_FIFO,INT_MAX,INT_MAX,nullptr))return 1;
    int overflow=sceKernelSignalSema(native,1);
    int destroyed=sceKernelDeleteSema(native);
    if(overflow!=static_cast<int>(0x80020016u)||destroyed){std::fprintf(output,"FAIL native semaphore overflow result=%x\n",overflow);return 1;}
#endif
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_semaphores_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL semaphores load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_semaphores_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android semaphores result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android semaphores native blocking/512 tokens/trywait/overflow/ABI canaries; process sharing unsupported\n");
    if(output!=stdout)std::fclose(output);return 0;
}
