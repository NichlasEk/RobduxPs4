#include <mcpelauncher/linker.h>
#include "providers.h"
#include "inet.h"
#include <cstdio>
#include <cerrno>
#include <cstdlib>
namespace {
int (*real_parse)(int,const char*,void*);
int wrong_family(int af,const char* text,void* out){return real_parse(af==10?2:af,text,out);}
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-inet-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 2;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();auto inet=cordial::inet_symbols();
#ifndef CORDIAL_ORBIS
    real_parse=reinterpret_cast<int(*)(int,const char*,void*)>(inet.at("inet_pton"));
    if(std::getenv("CORDIAL_INET_WRONG_FAMILY"))inet["inet_pton"]=reinterpret_cast<void*>(&wrong_family);
#endif
    for(const auto& entry:inet)symbols[entry.first]=entry.second;
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_inet_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL inet load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_inet_test"));
    auto* cases=static_cast<int*>(linker::dlsym(guest,"cordial_inet_cases"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android inet result=%d native_errno_preserved=%d cases=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,cases?*cases:-1);
    if(result||!isolated||!cases||*cases!=8||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android inet IPv4/IPv6/parse/format/bounds/errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
