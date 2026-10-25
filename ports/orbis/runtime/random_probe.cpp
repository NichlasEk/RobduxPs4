#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-random-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_random_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL random load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_random_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android random result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android rand/random reference sequences, seed boundaries and four-thread shared state; native errno isolated\n");
    if(output!=stdout)std::fclose(output);return 0;
}
