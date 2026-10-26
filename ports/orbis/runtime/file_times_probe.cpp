#include <mcpelauncher/linker.h>
#include "providers.h"
#include "file_times.h"
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include "paths.h"
#include <unistd.h>
static int ignored_update(const char*,const void*){return 0;}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-file_times-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);
#ifdef CORDIAL_ORBIS
    const char* root="/data";
#else
    char temporary[]="/tmp/cordial-times-XXXXXX";const char* root=mkdtemp(temporary);
#endif
    if(!root||!cordial::set_initial_guest_directory(root))return 2;
#ifndef CORDIAL_ORBIS
    struct Cleanup {const char* root;~Cleanup(){
        std::string file=std::string(root)+"/timestamp-test";::unlink(file.c_str());
        std::string dir=std::string(root)+"/timestamp-directory";::rmdir(dir.c_str());::rmdir(root);
    }} cleanup{root};
#endif
    linker::init();auto symbols=cordial::libc_symbols();auto file_times=cordial::file_time_symbols();
#ifndef CORDIAL_ORBIS
    if(std::getenv("CORDIAL_TIMES_IGNORE"))file_times["utime"]=reinterpret_cast<void*>(&ignored_update);
    if(std::getenv("CORDIAL_MICROTIMES_IGNORE"))file_times["utimes"]=reinterpret_cast<void*>(&ignored_update);
#endif
    for(const auto& entry:file_times)symbols[entry.first]=entry.second;
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_file_times_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL file_times load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_file_times_test"));
    auto* cases=static_cast<int*>(linker::dlsym(guest,"cordial_file_times_cases"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android file_times result=%d native_errno_preserved=%d cases=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,cases?*cases:-1);
    if(result||!isolated||!cases||*cases!=4||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android file_times timestamps/readback/current/errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
