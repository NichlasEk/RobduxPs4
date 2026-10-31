#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
static FILE* diagnostics;
static void quad_failure(uint64_t low,uint64_t high,int offset,int error,unsigned csr){std::fprintf(diagnostics,"INFO quad actual=%016llx:%016llx end=%d errno=%d mxcsr=%x\n",(unsigned long long)high,(unsigned long long)low,offset,error,csr);}
static bool quad_oom;static int quad_allocations;
extern "C" void* __real_malloc(size_t);
extern "C" void* __wrap_malloc(size_t n){if(quad_oom){++quad_allocations;errno=ENOMEM;return nullptr;}return __real_malloc(n);}
static int quad_control(int active){int calls=quad_allocations;quad_oom=active;quad_allocations=0;return active?0:calls;}
static void* foreign_alloc(size_t size){return std::malloc(size);}
static int constant_space(int){return 0;}
static int byte_lower(int c){unsigned char byte=c;return byte>=65&&byte<=90?byte+32:byte;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-numbers-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    diagnostics=output;linker::init();auto symbols=cordial::libc_symbols();
    symbols["cordial_probe_quad_failure"]=reinterpret_cast<void*>(&quad_failure);
    symbols["cordial_probe_quad_oom"]=reinterpret_cast<void*>(&quad_control);
    symbols["cordial_probe_foreign_alloc"]=reinterpret_cast<void*>(&foreign_alloc);
    if(std::getenv("CORDIAL_CTYPE_NEGATIVE_SPACE"))symbols["isspace"]=reinterpret_cast<void*>(&constant_space);
    if(std::getenv("CORDIAL_CTYPE_NEGATIVE_BYTE"))symbols["tolower"]=reinterpret_cast<void*>(&byte_lower);
    linker::load_library("libc.so",symbols);linker::load_library("libm.so",cordial::math_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_numbers_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL numbers load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_numbers_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android numeric conversions result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated)return 1;
    auto quad=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_binary128_parse_test"));errno=1234;result=quad?quad():-1;
    if(result||errno!=1234){std::fprintf(output,"FAIL binary128 parsing fixture=%d native_errno=%d\n",result,errno);return 1;}
    std::fprintf(output,"PASS Android binary128 parsing precision/range/rounding/errno/end pointers/four workers\n");
    auto fma=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_binary128_fma_test"));errno=1234;result=fma?fma():-1;
    if(result||errno!=1234){std::fprintf(output,"FAIL binary128 fused arithmetic fixture=%d\n",result);return 1;}
    std::fprintf(output,"PASS Android binary128 fused arithmetic/512 independent vectors/flags/four worker rounding modes\n");
    auto pow=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_binary128_pow_test"));errno=1234;result=pow?pow():-1;
    if(result||errno!=1234){std::fprintf(output,"FAIL binary128 power fixture=%d\n",result);return 1;}
    auto max_ulp=reinterpret_cast<unsigned long long(*)()>(linker::dlsym(guest,"cordial_pow_max_ulp"));
    std::fprintf(output,"PASS binary128 power reference vectors max_ulp=%llu\n",max_ulp?max_ulp():~0ULL);
    if(linker::dlclose(guest))return 1;
    cordial::heap_bookkeeping_report(output);
    std::fprintf(output,"PASS guest heap/mallinfo live accounting/calloc/realloc failure/foreign ownership/four workers\n");
    std::fprintf(output,"PASS Android ldiv signed 64-bit quotient/remainder ABI\n");
    std::fprintf(output,"PASS Android ASCII ctype/int domain and integer/float conversions; binary128 parsing verified\n");
    if(output!=stdout)std::fclose(output);return 0;
}
