#include <mcpelauncher/linker.h>
#include "providers.h"
#include "inet.h"
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <net/if.h>
#include <fcntl.h>
namespace {
unsigned wrong_index(const char*){return 65535;}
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
    if(std::getenv("CORDIAL_INTERFACE_WRONG_INDEX"))symbols["if_nametoindex"]=reinterpret_cast<void*>(&wrong_index);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_inet_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL inet load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_inet_test"));
    auto* cases=static_cast<int*>(linker::dlsym(guest,"cordial_inet_cases"));
    errno=1234;int result=test?test():-1;bool isolated=errno==1234;
    std::fprintf(output,"%s Android inet result=%d native_errno_preserved=%d cases=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,cases?*cases:-1);
    if(result||!isolated||!cases||*cases!=8)return 1;
    auto interfaces=reinterpret_cast<int(*)(const char*,unsigned)>(linker::dlsym(guest,"cordial_interface_test"));if(!interfaces)return 1;
    int before=0,after=0,count=0;for(int fd=0;fd<1024;fd++)if(::fcntl(fd,F_GETFD)>=0)before++;
    auto check=[&](const char* name,unsigned index){errno=1234;int rc=interfaces(name,index);std::fprintf(output,"INTERFACE %s index=%u result=%d errno_preserved=%d\n",name,index,rc,errno==1234);++count;return !rc&&errno==1234;};
#ifdef CORDIAL_ORBIS
    FILE* reference=std::fopen("/app0/interface-reference.txt","r");if(!reference)return 1;
    char name[16];unsigned index;bool good=true;
    while(std::fscanf(reference,"%u %15s",&index,name)==2)if(!check(name,index)){good=false;break;}
    std::fclose(reference);if(!good)return 1;
#else
    struct if_nameindex* list=::if_nameindex();if(!list)return 1;bool good=true;
    for(auto* entry=list;entry->if_index;entry++)if(!check(entry->if_name,entry->if_index)){good=false;break;}
    ::if_freenameindex(list);if(!good)return 1;
#endif
    for(int fd=0;fd<1024;fd++)if(::fcntl(fd,F_GETFD)>=0)after++;
    std::fprintf(output,"INTERFACE descriptors before=%d after=%d names=%d\n",before,after,count);
    if(!count||before!=after||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android inet IPv4/IPv6/parse/format/bounds/errors\n");
    if(output!=stdout)std::fclose(output);return 0;
}
