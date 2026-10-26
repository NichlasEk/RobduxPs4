#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-wide-memory-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_wide_memory_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL wide_memory load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_wide_memory_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android wide_memory result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated)return 1;
    auto utf8=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_utf8_test"));errno=1234;result=utf8?utf8():-1;
    if(result||errno!=1234){std::fprintf(output,"FAIL UTF-8 fixture=%d\n",result);return 1;}
    auto unicode=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_unicode_test"));errno=1234;result=unicode?unicode():-1;
    if(result||errno!=1234){std::fprintf(output,"FAIL Unicode fixture=%d\n",result);return 1;}
    std::fprintf(output,"PASS Unicode 17.0 classification/case ICU oracle across 1114112 code points/C and UTF-8/invalid values\n");
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS UTF-8 NDK state/canaries/all Unicode scalars/split sequences/errors/bounded strings/four explicit-state workers\n");
    std::fprintf(output,"PASS Android 32-bit wide memory/search/length/signed comparisons/overlap/canaries; UTF-8 conversion verified\n");
    if(output!=stdout)std::fclose(output);return 0;
}
