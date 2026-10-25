#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <string>
#include <unistd.h>
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-format-probe.log","w");const char* path="/data/format-data.txt";const char* concurrent="/data/format-threads.txt";
#else
    FILE* output=stderr;const char* path="format-data.txt";const char* concurrent="format-threads.txt";
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    // Exercise the native callback independently of the Android adapter.
    FILE* broken=std::fopen(path,"w");if(!broken)return 1;
    char pending[256];if(std::setvbuf(broken,pending,_IOFBF,sizeof(pending)))return 1;
    if(std::fprintf(broken,"pending:%d",17)!=10||close(fileno(broken)))return 1;
    errno=0;int flush=std::fflush(broken);
    bool failed_write=flush==EOF&&std::ferror(broken)&&errno==EBADF;
    std::fclose(broken);if(!failed_write){std::fprintf(output,"FAIL native closed-descriptor flush\n");return 1;}
    if(std::fflush(stdout)||std::ferror(stdout))return 1;
    std::fprintf(output,"PASS native empty flush and closed-descriptor write error\n");
    linker::init();auto libc=cordial::libc_symbols(),stdio=cordial::stdio_symbols();libc.insert(stdio.begin(),stdio.end());linker::load_library("libc.so",libc);
    for(int legacy=0;legacy<2;++legacy){
        const char* file=legacy?(argc>2?argv[2]:"/app0/libcordial_format_legacy_guest.so"):(argc>1?argv[1]:"/app0/libcordial_format_guest.so");
        void* guest=linker::dlopen(file,2);if(!guest){std::fprintf(output,"FAIL format load %s\n",linker::dlerror());return 1;}
        if(argc==4){auto fatal=reinterpret_cast<void(*)(int)>(linker::dlsym(guest,"cordial_format_fatal"));if(fatal)fatal(std::atoi(argv[3]));std::fprintf(output,"FAIL fatal format returned\n");return 1;}
        auto run=reinterpret_cast<int(*)(const char*,const char*)>(linker::dlsym(guest,"cordial_format_test"));errno=ERANGE;
        int result=run?run(path,concurrent):-1;bool isolated=errno==ERANGE;
        std::fprintf(output,"%s API%d Android format result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",legacy?21:26,result,isolated);
        if(result||!isolated){auto state=static_cast<int*>(linker::dlsym(guest,"cordial_format_stdout"));if(state)std::fprintf(output,"STDOUT result=%d errno=%d error=%d\n",state[0],state[1],state[2]);return 1;}
        FILE* check=std::fopen(path,"r");char actual[256]{};
        std::string expected="value|-00017|0x123456789abcdef0|7|1.250\nsecond:42\n";
        if(!legacy)expected+="redirect:3\nvredirect:4\n";
        if(!check||std::fread(actual,1,sizeof(actual),check)!=expected.size()||std::memcmp(actual,expected.data(),expected.size())){std::fprintf(output,"FAIL native format file readback\n");return 1;}
        std::fclose(check);
        check=std::fopen(concurrent,"r");if(!check)return 1;unsigned seen[2][32]{};int id,index,lines=0;
        while(std::fscanf(check,"T%d:%d\n",&id,&index)==2){if(id<1||id>2||index<0||index>=32)return 1;++seen[id-1][index];++lines;}
        std::fclose(check);if(lines!=64)return 1;
        for(const auto& row:seen)for(auto count:row)if(count!=1)return 1;
        if(linker::dlclose(guest))return 1;
    }
    std::fprintf(output,"PASS Android formatted output GP/SSE/stack/va_copy/stdio aliases/fortify bounds/concurrent files; binary128 rejected\n");
    if(output!=stderr)std::fclose(output);return 0;
}
