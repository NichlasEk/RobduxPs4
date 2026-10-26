#include "native_signals.h"
#include "jump.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cstring>
#include <signal.h>
#include <pthread.h>
#include <cerrno>
static int mask(int action) {
    sigset_t set{},current{};
    if(action>=0) {
        if(sigemptyset(&set)||sigaddset(&set,SIGHUP))return -1;
        if(pthread_sigmask(action?cordial::native_signal::block:cordial::native_signal::unblock,&set,nullptr))return -1;
    }
    if(pthread_sigmask(cordial::native_signal::replace,nullptr,&current))return -1;
    return sigismember(&current,SIGHUP);
}
int main(int argc,char** argv) {
    if(argc==2&&!std::strcmp(argv[1],"--symbols")) {
        for(const auto& entry:cordial::jump_symbols())std::printf("libc.so\t%s\n",entry.first.c_str());
        return 0;
    }
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-jump-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    sigset_t original{};if(pthread_sigmask(cordial::native_signal::replace,nullptr,&original))return 1;
    linker::init();auto symbols=cordial::libc_symbols();auto jumps=cordial::jump_symbols();symbols.insert(jumps.begin(),jumps.end());
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_jump_guest.so",2);
    if(!guest){std::fprintf(out,"FAIL jump load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(int(*)(int))>(linker::dlsym(guest,"cordial_jump_test"));
    auto registers=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_jump_register_test"));
    errno=ERANGE;
    int regs=registers?registers():-1;int result=run&&!regs?run(&mask):-1;bool preserved=errno==ERANGE;
    int restored=pthread_sigmask(cordial::native_signal::replace,&original,nullptr);
    if(result||regs||!preserved||restored){std::fprintf(out,"FAIL jump guest=%d registers=%d native_errno=%d restore=%d\n",result,regs,preserved,restored);return 1;}
    if(linker::dlclose(guest))return 1;
    std::fprintf(out,"PASS NDK jumps/registers/stack/values/canaries/mask save and no-save; client NOT started\n");
    if(out!=stdout)std::fclose(out);return 0;
}
