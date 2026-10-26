#include "providers.h"
#include "signals.h"
#include "signal_abi.h"
#include "jump.h"
#include <mcpelauncher/linker.h>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
using cordial::signal_abi::Action;
using cordial::signal_abi::Info;
using cordial::signal_abi::Context;
static int (*real_action)(int,const Action*,Action*);
static uintptr_t fault_handlers[32];
static int fake_mask(int,const uint64_t*,uint64_t*){return 0;}
static int fake_action(int,const Action*,Action*){return 0;}
static void discard_context(int signal,Info* info,Context* context){
    auto original_rax=context->machine.registers[13];unsigned char fp[416];std::memcpy(fp,reinterpret_cast<void*>(context->machine.fp),sizeof(fp));
    reinterpret_cast<void(*)(int,Info*,Context*)>(fault_handlers[signal])(signal,info,context);
    context->machine.registers[13]=original_rax;std::memcpy(reinterpret_cast<void*>(context->machine.fp),fp,sizeof(fp));
}
static int control_action(int signal,const Action* action,Action* old){
    if(action&&(signal==4||signal==11)&&(action->flags&4)&&action->callback>1){
        Action changed=*action;fault_handlers[signal]=changed.callback;changed.callback=reinterpret_cast<uintptr_t>(&discard_context);return real_action(signal,&changed,old);
    }
    return real_action(signal,action,old);
}
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-signals-probe.log","w");
#else
    FILE* out=stderr;
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols(),signals=cordial::signal_symbols(),jumps=cordial::jump_symbols();
    real_action=reinterpret_cast<int(*)(int,const Action*,Action*)>(signals.at("sigaction"));
    if(std::getenv("CORDIAL_SIGNALS_FAKE_ACTION"))signals["sigaction"]=reinterpret_cast<void*>(&fake_action);
    if(std::getenv("CORDIAL_SIGNALS_NO_CONTEXT_RETURN"))signals["sigaction"]=reinterpret_cast<void*>(&control_action);
    if(std::getenv("CORDIAL_MASK_NOOP"))signals["pthread_sigmask"]=reinterpret_cast<void*>(&fake_mask);
    symbols.insert(signals.begin(),signals.end());symbols.insert(jumps.begin(),jumps.end());linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_signals_guest.so",2);if(!guest){std::fprintf(out,"FAIL signals load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_signals_test"));errno=1234;int result=run?run():-1;bool isolated=errno==1234;
    std::fprintf(out,"%s Android signals result=%d native_errno_preserved=%d\n",result||!isolated?"FAIL":"PASS",result,isolated);
    if(result||!isolated){auto* s=static_cast<int*>(linker::dlsym(guest,"cordial_signals_state"));if(s)std::fprintf(out,"STATE errors=%d faults=%d\n",s[0],s[1]);return 1;}
    auto* state=static_cast<int*>(linker::dlsym(guest,"cordial_signals_state"));if(!state||state[0]||state[1]!=8||state[2]!=3)return 1;
    std::fprintf(out,"READBACK thread mask delivered callbacks=%d\n",state[2]);
    std::fprintf(out,"READBACK Android fault callbacks=%d errors=%d\n",state[1],state[0]);
    std::fprintf(out,"PASS Android signal actions/delivery/context/alternate stack/errno/threads/nonlocal return; unsupported masks rejected\n");return 0;
}
