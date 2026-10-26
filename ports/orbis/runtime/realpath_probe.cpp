#include <mcpelauncher/linker.h>
#include "providers.h"
#include "paths.h"
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <filesystem>
#include <cstring>
namespace {char* wrong_path(const char*,char* out){if(out)std::strcpy(out,"/");return out;}}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-realpath-probe.log","w");const char* root="/data/realpath-fixture";int native=1;
#else
    FILE* output=stdout;char temporary[]="/tmp/cordial-realpath-XXXXXX";const char* root=mkdtemp(temporary);int native=0;
    if(!root)return 2;
    struct Cleanup {const char* path;~Cleanup(){std::filesystem::remove_all(path);}} cleanup{root};
    std::filesystem::path base=root;std::filesystem::create_directories(base/"d/sub");
    FILE* file=std::fopen((base/"file").c_str(),"w");if(!file)return 2;std::fclose(file);
    std::filesystem::create_symlink("d/sub",base/"link");std::filesystem::create_symlink("missing",base/"broken");
    std::filesystem::create_symlink("loopb",base/"loopa");std::filesystem::create_symlink("loopa",base/"loopb");
#endif
    if(!output||!cordial::set_initial_guest_directory(root))return 2;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    if(std::getenv("CORDIAL_REALPATH_WRONG"))symbols["realpath"]=reinterpret_cast<void*>(&wrong_path);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_realpath_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL realpath load %s\n",linker::dlerror());return 2;}
    auto test=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_realpath_test"));errno=1234;int result=test?test(native):-1;
    bool isolated=errno==1234;std::fprintf(output,"%s Android realpath result=%d native_errno_preserved=%d native_symlink_refusal=%d\n",result||!isolated?"FAIL":"PASS",result,isolated,native);
    if(result||!isolated||linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android realpath paths/allocation/traversal/errors\n");if(output!=stdout)std::fclose(output);return 0;
}
