#include "file_trace.h"
#include "asset_io_trace.h"
#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <cerrno>
int main(int argc,char** argv){
    const char* path="block-io-probe.bin";
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-block-io-probe.log","w");path="/data/block-io-probe.bin";
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();auto streams=cordial::stdio_symbols();symbols.insert(streams.begin(),streams.end());
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_block_io_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL block I/O load %s\n",linker::dlerror());return 1;}
    if(argc>2){
        auto fatal=reinterpret_cast<int(*)(const char*,int)>(linker::dlsym(guest,"cordial_block_io_fatal"));
        std::fprintf(output,"BEGIN Android block I/O bounds violation\n");
        if(fatal)fatal(path,argv[2][0]=='1');return 1;
    }
    auto test=reinterpret_cast<int(*)(const char*)>(linker::dlsym(guest,"cordial_block_io_test"));
    // Repeat the existing guest buffer/EOF/errno contract with tracing enabled.
    // This catches diagnostics accidentally changing errno or stream positions.
    cordial::file_trace_enabled.store(true);
    FILE* asset_log=std::tmpfile();
    if(!asset_log)return 1;
    cordial::asset_io::output.store(asset_log);
    auto guest_open=reinterpret_cast<FILE*(*)(const char*,const char*)>(streams.at("fopen"));
    if(guest_open("absent-asset-probe/missing.bin","rb"))return 1;
    errno=1234;int result=test?test(path):-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android block I/O result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    cordial::asset_io::output.store(nullptr);
    std::rewind(asset_log);
    bool missing=false,short_read=false;
    char line[512];
    while(std::fgets(line,sizeof(line),asset_log)){
        missing |= std::strstr(line,"op=fopen ") && std::strstr(line,"result=-1 error=2 ");
        short_read |= std::strstr(line,"op=fread ") && std::strstr(line,"error=0 ");
    }
    std::fclose(asset_log);
    if(!missing || !short_read)return 1;
    if(result||!isolated||cordial::file_trace_count.load()==0)return 1;
    errno=1234;*cordial_guest_errno()=88;
    cordial::file_trace_count.store(200000);
    cordial::file_event("limit-test",-1,0,-1,nullptr);
    if(errno!=1234||*cordial_guest_errno()!=88)return 1;
    cordial::file_trace_enabled.store(false);
    const unsigned char expected[]={0,1,2,3,0xfc,0xfd,0xfe,0xff};unsigned char actual[9];
    FILE* file=std::fopen(path,"rb");if(!file||std::fread(actual,1,9,file)!=8||std::memcmp(actual,expected,8))return 1;
    if(std::fclose(file)||std::remove(path)||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android fortified block I/O bounds/overflow/stream flags/position/canaries and native readback\n");
    if(output!=stdout)std::fclose(output);return 0;
}
