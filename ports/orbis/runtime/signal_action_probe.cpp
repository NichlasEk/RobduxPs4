#include "native_signals.h"
#include <cstdio>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <cerrno>
#include <time.h>
#include <cstdlib>
#ifdef CORDIAL_ORBIS
// Public ps4sdk/FreeBSD ABI, independent of the SDK's Linux-valued macros.
// INFERRED for physical PS4 until this fixture is run on a console.
struct Mask {uint32_t bits[4];};
struct Action {void (*handler)(int);int flags;Mask mask;};
static_assert(sizeof(Action)==32&&offsetof(Action,flags)==8&&offsetof(Action,mask)==12,"raw Orbis sigaction");
extern "C" int action(int,const Action*,Action*) __asm__("sigaction");
constexpr int first=30,second=31,restart=2,info_flag=64;
void mask_add(Action& a,int signal){a.mask.bits[(signal-1)/32]|=uint32_t(1)<<((signal-1)%32);}
bool mask_has(const Action& a,int signal){return (a.mask.bits[(signal-1)/32]>>((signal-1)%32))&1;}
void handler_set(Action& a,void (*handler)(int)){a.handler=handler;}
void (*handler_get(const Action& a))(int){return a.handler;}
int& flags(Action& a){return a.flags;}
#else
using Action=struct sigaction;
int action(int signal,const Action* a,Action* old){return ::sigaction(signal,a,old);}
constexpr int first=SIGUSR1,second=SIGUSR2,restart=SA_RESTART,info_flag=SA_SIGINFO;
void mask_add(Action& a,int signal){sigaddset(&a.sa_mask,signal);}
bool mask_has(const Action& a,int signal){return sigismember(&a.sa_mask,signal)==1;}
void handler_set(Action& a,void (*handler)(int)){a.sa_handler=handler;}
void (*handler_get(const Action& a))(int){return a.sa_handler;}
int& flags(Action& a){return a.sa_flags;}
#endif
#ifdef CORDIAL_ORBIS
struct AltStack {void* pointer;size_t size;int flags;int padding;};
static_assert(sizeof(AltStack)==24&&offsetof(AltStack,size)==8&&offsetof(AltStack,flags)==16,"raw Orbis stack");
extern "C" int alternate(const AltStack*,AltStack*) __asm__("sigaltstack");
constexpr int stack_disable=4,stack_active=1,on_stack=1;
void stack_set(AltStack& s,void* p,size_t n,int flags){s={p,n,flags,0};}
void* stack_pointer(const AltStack& s){return s.pointer;}
size_t stack_size(const AltStack& s){return s.size;}
int stack_flags(const AltStack& s){return s.flags;}
#else
using AltStack=stack_t;
int alternate(const AltStack* s,AltStack* old){return sigaltstack(s,old);}
constexpr int stack_disable=SS_DISABLE,stack_active=SS_ONSTACK,on_stack=SA_ONSTACK;
void stack_set(AltStack& s,void* p,size_t n,int flags){s={};s.ss_sp=p;s.ss_size=n;s.ss_flags=flags;}
void* stack_pointer(const AltStack& s){return s.ss_sp;}
size_t stack_size(const AltStack& s){return s.ss_size;}
int stack_flags(const AltStack& s){return s.ss_flags;}
#endif
static uintptr_t stack_low=0,stack_high=0;
static volatile sig_atomic_t stack_seen=0,stack_query_ok=0,stack_disable_error=0;
static void stacked(int){
    volatile unsigned char local=0;
    auto address=reinterpret_cast<uintptr_t>(&local);
    stack_seen=address>=stack_low&&address<stack_high;
    AltStack observed{};
    stack_query_ok=!alternate(nullptr,&observed)&&stack_flags(observed)==stack_active&&
        reinterpret_cast<uintptr_t>(stack_pointer(observed))==stack_low&&stack_size(observed)==stack_high-stack_low;
    AltStack disabled{};stack_set(disabled,nullptr,0,stack_disable);
    errno=0;stack_disable_error=alternate(&disabled,nullptr)==-1&&errno==EPERM;
}
static volatile sig_atomic_t calls=0,last=0,info_ok=0,own_mask=0,other_mask=0;
static void one(int signal){last=signal;calls=1;}
static void two(int signal){last=signal;calls=2;sigset_t current{};
    if(!pthread_sigmask(cordial::native_signal::replace,nullptr,&current)){own_mask=sigismember(&current,first);other_mask=sigismember(&current,second);}
}
static void detailed(int signal,void* info,void* context){
    last=signal;calls=3;
    if(!info||!context||info==context)return;
    int number,code,pid;
    std::memcpy(&number,info,4);std::memcpy(&code,static_cast<char*>(info)+8,4);
#ifdef CORDIAL_ORBIS
    std::memcpy(&pid,static_cast<char*>(info)+12,4);constexpr int thread_code=0x10007;
#else
    pid=static_cast<siginfo_t*>(info)->si_pid;constexpr int thread_code=SI_TKILL;
#endif
    info_ok=number==first&&code==thread_code&&pid==getpid();
}
struct Delivery {pthread_t target;int fd,result;};
static void* deliver(void* argument){
    auto* d=static_cast<Delivery*>(argument);timespec delay{0,20000000};nanosleep(&delay,nullptr);
    d->result=pthread_kill(d->target,first);nanosleep(&delay,nullptr);
    if(write(d->fd,"x",1)!=1)d->result=-1;return nullptr;
}
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL native sigaction line=%d errno=%d\n",__LINE__,errno);return 1;}}while(0)
int main(){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-signal-action-probe.log","w");
#else
    FILE* out=stdout;
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    Action original{};CHECK(!action(first,nullptr,&original));
    struct Restore {Action original;~Restore(){action(first,&original,nullptr);}} restore{original};
    Action installed{};handler_set(installed,one);flags(installed)=restart;mask_add(installed,second);
    CHECK(!action(first,&installed,nullptr));
    Action a{},b{};CHECK(!action(first,nullptr,&a));CHECK(!action(first,nullptr,&b));
    std::fprintf(out,"QUERY first=%p second=%p wanted=%p flags=%x/%x\n",reinterpret_cast<void*>(handler_get(a)),reinterpret_cast<void*>(handler_get(b)),reinterpret_cast<void*>(one),flags(a),flags(b));
    CHECK(handler_get(a)==one&&handler_get(b)==one&&mask_has(a,second)&&mask_has(b,second));
#ifdef CORDIAL_ORBIS
    CHECK(flags(a)==restart&&flags(b)==restart); // No leaked Linux SA_RESTORER bit.
#else
    CHECK((flags(a)&restart)&&(flags(b)&restart));
#endif
    handler_set(installed,two);CHECK(!action(first,&installed,&a)&&handler_get(a)==one&&mask_has(a,second));
    CHECK(!pthread_kill(pthread_self(),first)&&calls==2&&last==first&&own_mask==1&&other_mask==1);
#ifdef CORDIAL_ORBIS
    flags(installed)=restart|16;
#else
    flags(installed)=restart|SA_NODEFER;
#endif
    CHECK(!action(first,&installed,nullptr));CHECK(!pthread_kill(pthread_self(),first)&&own_mask==0&&other_mask==1);
    handler_set(installed,reinterpret_cast<void(*)(int)>(uintptr_t(1)));CHECK(!action(first,&installed,&a)&&handler_get(a)==two);
    CHECK(!action(first,nullptr,&a)&&handler_get(a)==reinterpret_cast<void(*)(int)>(uintptr_t(1)));
    CHECK(!pthread_kill(pthread_self(),first)&&calls==2);
    installed={};handler_set(installed,reinterpret_cast<void(*)(int)>(detailed));flags(installed)=info_flag|restart;
    CHECK(!action(first,&installed,nullptr));CHECK(!pthread_kill(pthread_self(),first)&&calls==3&&last==first&&info_ok);
    for(int restarting=0;restarting<2;++restarting){
        installed={};handler_set(installed,one);flags(installed)=restarting?restart:0;CHECK(!action(first,&installed,nullptr));
        int pair[2];CHECK(!pipe(pair));Delivery delivery{pthread_self(),pair[1],-1};pthread_t thread;calls=0;
        CHECK(!pthread_create(&thread,nullptr,deliver,&delivery));char byte=0;errno=0;ssize_t result=read(pair[0],&byte,1);int error=errno;
        CHECK(!pthread_join(thread,nullptr)&&!delivery.result&&calls==1);
        if(restarting)CHECK(result==1&&byte=='x');
        else {CHECK(result==-1&&error==EINTR);CHECK(read(pair[0],&byte,1)==1&&byte=='x');}
        CHECK(!close(pair[0])&&!close(pair[1]));
    }
    // Query into dirty output: the backend must replace flags, not OR them.
    AltStack saved_stack{};CHECK(!alternate(nullptr,&saved_stack));
    struct StackRestore {AltStack saved;~StackRestore(){alternate(&saved,nullptr);}} stack_restore{saved_stack};
    AltStack queried;std::memset(&queried,0xa5,sizeof(queried));CHECK(!alternate(nullptr,&queried));
    CHECK(stack_flags(queried)==stack_flags(saved_stack)&&stack_pointer(queried)==stack_pointer(saved_stack)&&stack_size(queried)==stack_size(saved_stack));
    constexpr size_t guard=4096,capacity=128*1024;
    auto* area=static_cast<unsigned char*>(std::malloc(capacity+2*guard));CHECK(area);std::memset(area,0x5a,capacity+2*guard);
    AltStack candidate{},sentinel{},before{};std::memset(&sentinel,0xa5,sizeof(sentinel));before=sentinel;
    stack_set(candidate,area+guard,capacity,0x80);errno=0;
    CHECK(alternate(&candidate,&sentinel)==-1&&errno==EINVAL&&!std::memcmp(&sentinel,&before,sizeof(sentinel)));
    stack_set(candidate,area+guard,1,0);errno=0;
    CHECK(alternate(&candidate,&sentinel)==-1&&errno==ENOMEM&&!std::memcmp(&sentinel,&before,sizeof(sentinel)));
    CHECK(!alternate(nullptr,&queried)&&stack_flags(queried)==stack_flags(saved_stack)&&stack_pointer(queried)==stack_pointer(saved_stack)&&stack_size(queried)==stack_size(saved_stack));
    // Installation/query only: a small stack must never be silently enlarged.
    // Delivery below uses a separate, adequately sized allocation range.
    stack_set(candidate,area+guard,8192,0);CHECK(!alternate(&candidate,nullptr));
    CHECK(!alternate(nullptr,&queried)&&stack_size(queried)==8192&&stack_pointer(queried)==area+guard&&stack_flags(queried)==0);
    stack_set(candidate,area+guard,capacity,0);CHECK(!alternate(&candidate,nullptr));
    stack_low=reinterpret_cast<uintptr_t>(area+guard);stack_high=stack_low+capacity;
    installed={};handler_set(installed,stacked);flags(installed)=on_stack;CHECK(!action(first,&installed,nullptr));
    CHECK(!pthread_kill(pthread_self(),first)&&stack_seen&&stack_query_ok&&stack_disable_error);
    CHECK(!alternate(nullptr,&queried)&&stack_flags(queried)==0&&stack_size(queried)==capacity);
    for(size_t i=0;i<guard;++i)CHECK(area[i]==0x5a&&area[guard+capacity+i]==0x5a);
    stack_set(candidate,nullptr,0,stack_disable);CHECK(!alternate(&candidate,nullptr));
    std::memset(&queried,0xa5,sizeof(queried));CHECK(!alternate(nullptr,&queried)&&stack_flags(queried)==stack_disable);
    CHECK(!alternate(&saved_stack,nullptr));std::free(area);
    std::fprintf(out,"PASS native alternate stack exact bounds/query/errors/on-stack delivery/disable/canaries\n");
    installed={};handler_set(installed,one);
#ifdef CORDIAL_ORBIS
    flags(installed)=4;
#else
    flags(installed)=SA_RESETHAND;
#endif
    CHECK(!action(first,&installed,&a)&&handler_get(a)==stacked);
    CHECK(!pthread_kill(pthread_self(),first)&&calls==1);CHECK(!action(first,nullptr,&a)&&!handler_get(a));
    installed={};CHECK(!action(first,&installed,&a)&&!handler_get(a));
    CHECK(!action(first,nullptr,&a)&&!handler_get(a));
    std::fprintf(out,"PASS native sigaction query/replace/masks/flags/delivery/ignore/default/siginfo; context registers unverified\n");return 0;
}
