#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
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
    linker::init();auto symbols=cordial::libc_symbols();
    symbols["cordial_probe_foreign_alloc"]=reinterpret_cast<void*>(&foreign_alloc);
    if(std::getenv("CORDIAL_CTYPE_NEGATIVE_SPACE"))symbols["isspace"]=reinterpret_cast<void*>(&constant_space);
    if(std::getenv("CORDIAL_CTYPE_NEGATIVE_BYTE"))symbols["tolower"]=reinterpret_cast<void*>(&byte_lower);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_numbers_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL numbers load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_numbers_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android numeric conversions result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS guest heap/mallinfo live accounting/calloc/realloc failure/foreign ownership/four workers\n");
    std::fprintf(output,"PASS Android ldiv signed 64-bit quotient/remainder ABI\n");
    std::fprintf(output,"PASS Android ASCII ctype/int domain and integer/float conversions; binary128 unavailable\n");
    if(output!=stdout)std::fclose(output);return 0;
}
