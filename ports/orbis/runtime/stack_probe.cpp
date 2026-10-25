#include "providers.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <unistd.h>
static uintptr_t* guard;
static void intact(){}
static void corrupt(){*guard^=0x100;}
int main(int argc,char** argv) {
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-stack-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    errno=1234;auto symbols=cordial::stack_symbols();
    guard=static_cast<uintptr_t*>(symbols.at("__stack_chk_guard"));
    const uintptr_t original=*guard;
    if(errno!=1234||!original||(reinterpret_cast<uintptr_t>(guard)%8))return 1;
    if(cordial::stack_symbols().at("__stack_chk_guard")!=guard||*guard!=original)return 1;
    linker::init();linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_stack_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL stack guest load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(void(*)())>(linker::dlsym(guest,"cordial_protected_test"));
    auto read=reinterpret_cast<uintptr_t(*)()>(linker::dlsym(guest,"cordial_read_guard"));
    if(!run||!read||read()!=original)return 1;
    bool corruption=argc>2&&!std::strcmp(argv[2],"--corrupt");
#ifdef CORDIAL_ORBIS
    FILE* flag=std::fopen("/app0/stack-corrupt","r");
    corruption=flag!=nullptr;if(flag)std::fclose(flag);
#endif
    if(corruption) {
        std::fprintf(out,"BEGIN deliberate guard corruption\n");run(&corrupt);
        std::fprintf(out,"FAIL corrupted stack guard returned\n");return 1;
    }
    unsigned expected=0;for(int i=0;i<64;++i)expected+=i^0x5a;
    for(int i=0;i<8;++i)if(run(&intact)!=int(expected)||read()!=original)return 1;
    if(linker::dlclose(guest))return 1;
    std::fprintf(out,"PASS compiler-protected Android global guard/import/identity/stability; no TLS guard claim\n");
    if(out!=stdout)std::fclose(out);return 0;
}
