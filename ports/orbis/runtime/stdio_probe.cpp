#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
int main(int argc,char** argv) {
    if(argc==2 && !std::strcmp(argv[1],"--symbols")) {
        for(const auto& entry:cordial::stdio_symbols()) std::printf("libc.so\t%s\n",entry.first.c_str());
        return 0;
    }
    FILE* out=stderr;
    const char* path="stdio-probe-data.bin";
    const char* descriptor_path="stdio-probe-descriptor.bin";
    const char* capture="stdio-probe-stdout.bin";
    const char* absent="stdio-probe-absent/file";
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-stdio-probe.log","w");if(!out)return 1;
    path="/data/stdio-probe-data.bin";descriptor_path="/data/stdio-probe-descriptor.bin";
    absent="/data/stdio-probe-absent/file";capture="/data/stdio-probe-stdout.bin";
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    auto streams=cordial::stdio_symbols();symbols.insert(streams.begin(),streams.end());
    void* libc=linker::load_library("libc.so",symbols);
    auto input=static_cast<FILE**>(linker::dlsym(libc,"stdin"));
    auto output=static_cast<FILE**>(linker::dlsym(libc,"stdout"));
    auto errors=static_cast<FILE**>(linker::dlsym(libc,"stderr"));
    auto legacy=static_cast<unsigned char*>(linker::dlsym(libc,"__sF"));
    if(!input||!output||!errors||!legacy)return 1;
    if(reinterpret_cast<void*>(*input)!=legacy || reinterpret_cast<void*>(*output)!=legacy+152 ||
       reinterpret_cast<void*>(*errors)!=legacy+304)return 1;
#ifndef CORDIAL_ORBIS
    if(!std::freopen(capture,"w",stdout))return 1;
#endif
    for(int abi=0;abi<2;++abi) {
    const char* library=abi ? (argc>2?argv[2]:"/app0/libcordial_stdio_legacy_guest.so") :
                             (argc>1?argv[1]:"/app0/libcordial_stdio_guest.so");
    void* guest=linker::dlopen(library,2);
    if(!guest){std::fprintf(out,"FAIL stdio load %s\n",linker::dlerror());return 1;}
    auto identity=reinterpret_cast<int(*)(void*,void*,void*)>(linker::dlsym(guest,"cordial_stdio_identity"));
    if(!identity||!identity(*input,*output,*errors)){std::fprintf(out,"FAIL stream identity ABI %d\n",abi);return 1;}
    auto run=reinterpret_cast<int(*)(const char*,int,const char*)>(linker::dlsym(guest,"cordial_stdio_test"));
    int fd=::open(descriptor_path,O_WRONLY|O_CREAT|O_TRUNC,0600);if(fd<0)return 1;
    errno=ERANGE;
    int result=run?run(path,fd,absent):-1;
    bool native_errno=errno==ERANGE;
    std::fprintf(out,"%s API%d NDK stdio result=%d native_errno_preserved=%d\n",result||!native_errno?"FAIL":"PASS",abi?21:26,result,native_errno);
    auto descriptors=static_cast<int*>(linker::dlsym(guest,"cordial_stdio_descriptors"));
    if(descriptors)std::fprintf(out,"DESCRIPTORS guest=%d,%d,%d native=%d,%d,%d\n",descriptors[0],descriptors[1],descriptors[2],fileno(stdin),fileno(stdout),fileno(stderr));
    auto error_result=static_cast<int*>(linker::dlsym(guest,"cordial_stdio_error_result"));
    if(error_result)std::fprintf(out,"WRITE_ERROR count=%d flag=%d errno=%d\n",error_result[0],error_result[1],error_result[2]);
    if(result||!native_errno)return 1;
    FILE* check=std::fopen(descriptor_path,"r");char data[16]={};
    if(!check||std::fread(data,1,16,check)!=10||std::memcmp(data,"descriptor",10))return 1;
    std::fclose(check);
    auto wide=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_wide_stdio_test"));
    errno=ERANGE;int wide_result=wide?wide(path):-1;
    if(wide_result||errno!=ERANGE){std::fprintf(out,"FAIL API%d wide stream fixture=%d native_errno=%d\n",abi?21:26,wide_result,errno);return 1;}
    std::fprintf(out,"PASS API%d UTF-8 wide streams/pushback/EOF/invalid input/read-only output/legacy stdin\n",abi?21:26);
    if(linker::dlclose(guest))return 1;
    }
    if(std::fflush(stdout))return 1;
#ifndef CORDIAL_ORBIS
    FILE* capture_file=std::fopen(capture,"rb");unsigned char actual[64]={};
    const unsigned char expected[]={ 'N','D','K',' ','s','t','d','i','o',' ','s','t','d','o','u','t','\n','A',0,'Z' };
    if(!capture_file||std::fread(actual,1,sizeof(actual),capture_file)!=2*sizeof(expected)||
       std::memcmp(actual,expected,sizeof(expected))||std::memcmp(actual+sizeof(expected),expected,sizeof(expected))) {
        std::fprintf(out,"FAIL legacy/modern stdout readback\n");return 1;
    }
    std::fclose(capture_file);
    std::fprintf(out,"PASS host shared stdout binary readback\n");
#endif
    std::fprintf(out,"PASS API21 __sF stride/API26 pointer identity/standard stream calls\n");
    std::fprintf(out,"PASS Android stdio streams/data/seek/EOF/errors/descriptor ownership; formatted output tested separately\n");
    if(out!=stderr)std::fclose(out);return 0;
}
