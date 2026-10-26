#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cstdarg>
static int (*real_scan)(const char*,const char*,va_list);
static int unchecked(const char* input,const char* format,...){
    va_list a;va_start(a,format);int result=std::strstr(format,"Lf")?::vsscanf(input,format,a):real_scan(input,format,a);va_end(a);return result;
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-scan-probe.log","w");const char* path="/data/scan-data.txt";
#else
    FILE* out=stderr;const char* path="scan-data.txt";
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    int native_value=99;errno=0;int native_result=::sscanf("x","%d",&native_value);int native_errno=errno;
    std::fprintf(out,"NATIVE mismatch result=%d errno=%d value=%d\n",native_result,native_errno,native_value);
    linker::init();auto symbols=cordial::libc_symbols(),stdio=cordial::stdio_symbols();
    real_scan=reinterpret_cast<int(*)(const char*,const char*,va_list)>(stdio.at("vsscanf"));
    if(std::getenv("CORDIAL_SCAN_UNCHECKED"))stdio["sscanf"]=reinterpret_cast<void*>(&unchecked);
    symbols.insert(stdio.begin(),stdio.end());linker::load_library("libc.so",symbols);
    for(int legacy=0;legacy<2;++legacy){
        // Use standard pushback to feed the real native stdin object. The SDK's
        // freopen uses an unavailable __dup3 path; it is not a guest export.
        const char* input="1 2 3 4 ";for(int i=7;i>=0;--i)if(std::ungetc(input[i],stdin)==EOF){std::fprintf(out,"FAIL native stdin pushback\n");return 1;}
        const char* file=legacy?(argc>2?argv[2]:"/app0/libcordial_scan_legacy_guest.so"):(argc>1?argv[1]:"/app0/libcordial_scan_guest.so");
        void* guest=linker::dlopen(file,2);if(!guest){std::fprintf(out,"FAIL scan load %s\n",linker::dlerror());return 1;}
        auto run=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_scan_test"));errno=1234;int result=run?run(path):-1;bool isolated=errno==1234;
        std::fprintf(out,"%s API%d Android scan result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",legacy?21:26,result,isolated);
        if(result||!isolated){auto state=static_cast<int*>(linker::dlsym(guest,"cordial_scan_state"));if(state)std::fprintf(out,"SCAN_STATE result=%d errno=%d error=%d final_errno=%d\n",state[0],state[1],state[2],state[3]);return 1;}if(std::fgetc(stdin)!=' '){std::fprintf(out,"FAIL native stdin remainder\n");return 1;}if(linker::dlclose(guest))return 1;
    }
    std::fprintf(out,"PASS Android scanned input integers/floats/scansets/counts/va_copy/stdio aliases/EOF/errors/threads; binary128 rejected\n");
    return 0;
}
