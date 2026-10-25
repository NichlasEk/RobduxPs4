#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-error-strings-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libc.so",cordial::libc_symbols());
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_error_strings_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL error strings load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_error_strings_test"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android error strings result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android strerror/POSIX/GNU bounds/unknown errors/four thread buffers; native errno isolated\n");
    if(output!=stdout)std::fclose(output);return 0;
}
