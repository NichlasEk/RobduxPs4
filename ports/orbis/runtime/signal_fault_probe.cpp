// Own instructions only; raw context offsets follow the public emulator ABI.
// INFERRED for physical Orbis until hardware validation.
#include "native_signals.h"
#include <cstdlib>
#include <cerrno>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <pthread.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <xmmintrin.h>
extern "C" void fixture_fault(uint64_t*);
extern "C" char fixture_illegal[],fixture_resume[],fixture_bad_read[],fixture_read_resume[];
extern "C" void fixture_segv(uint64_t*);
asm(".text\n.p2align 4\n.global fixture_fault\n.type fixture_fault,@function\nfixture_fault:\n"
    "movabs $0x55aa55aa55aa55aa,%r11\nmov %r11,-8(%rsp)\nmov %r11,-128(%rsp)\n"
    "movabs $0x0102030405060708,%rax\nmovq %rax,%xmm0\n"
    "movabs $0x1122334455667788,%rax\nmovabs $0x123456789abcdef0,%r10\n"
    ".global fixture_illegal\nfixture_illegal:\nud2\n.global fixture_resume\nfixture_resume:\n"
    "mov %rax,0(%rdi)\nmov %r10,8(%rdi)\nmovq %xmm0,16(%rdi)\n"
    "mov -8(%rsp),%r11\nmov %r11,24(%rdi)\nmov -128(%rsp),%r11\nmov %r11,32(%rdi)\nret\n.size fixture_fault,.-fixture_fault\n");
asm(".text\n.p2align 4\n.global fixture_segv\n.type fixture_segv,@function\nfixture_segv:\n"
    "movabs $0x55aa55aa55aa55aa,%r11\nmov %r11,-8(%rsp)\nmov %r11,-128(%rsp)\n"
    "movabs $0x0102030405060708,%rax\nmovq %rax,%xmm0\n"
    "movabs $1,%rax\nmovabs $0x123456789abcdef0,%r10\n"
    ".global fixture_bad_read\nfixture_bad_read:\nmov (%rax),%rax\n.global fixture_read_resume\nfixture_read_resume:\n"
    "mov %rax,0(%rdi)\nmov %r10,8(%rdi)\nmovq %xmm0,16(%rdi)\n"
    "mov -8(%rsp),%r11\nmov %r11,24(%rdi)\nmov -128(%rsp),%r11\nmov %r11,32(%rdi)\nret\n.size fixture_segv,.-fixture_segv\n");
enum Register {rax,r10,rdi,rsp,rip,trap};
#ifdef CORDIAL_ORBIS
struct Action {void (*handler)(int);int flags;uint32_t mask[4];};
struct Stack {void* pointer;size_t size;int flags;int pad;};
extern "C" int action(int,const Action*,Action*) __asm__("sigaction");
extern "C" int alternate(const Stack*,Stack*) __asm__("sigaltstack");
constexpr int detailed=64,onstack=1,nodefer=16,reset=4;
void install(Action& a,void (*fn)(int,void*,void*),int flags){a={};a.handler=reinterpret_cast<void(*)(int)>(fn);a.flags=flags;a.mask[0]=1u<<30;}
void* callback(const Action& a){return reinterpret_cast<void*>(a.handler);}
void stack_set(Stack& s,void* p,size_t n){s={p,n,0,0};}
uint64_t& reg(void* c,Register r){static constexpr unsigned offsets[]={56,80,8,184,160,128};return *reinterpret_cast<uint64_t*>(static_cast<char*>(c)+64+offsets[r]);}
unsigned char* fp(void* c){return reinterpret_cast<unsigned char*>(c)+320;}
sigset_t& saved_mask(void* c){return *static_cast<sigset_t*>(c);}
int info_number(void* p){return *static_cast<int*>(p);}
int info_code(void* p){return *(static_cast<int*>(p)+2);}
void* info_address(void* p){return *reinterpret_cast<void**>(static_cast<char*>(p)+24);}
#else
using Action=struct sigaction;using Stack=stack_t;
int action(int n,const Action* a,Action* old){return sigaction(n,a,old);}
int alternate(const Stack* s,Stack* old){return sigaltstack(s,old);}
constexpr int detailed=SA_SIGINFO,onstack=SA_ONSTACK,nodefer=SA_NODEFER,reset=SA_RESETHAND;
void install(Action& a,void (*fn)(int,void*,void*),int flags){a={};a.sa_sigaction=reinterpret_cast<void(*)(int,siginfo_t*,void*)>(fn);a.sa_flags=flags;sigaddset(&a.sa_mask,SIGUSR2);}
void* callback(const Action& a){return reinterpret_cast<void*>(a.sa_handler);}
void stack_set(Stack& s,void* p,size_t n){s={};s.ss_sp=p;s.ss_size=n;}
uint64_t& reg(void* c,Register r){static constexpr int indices[]={REG_RAX,REG_R10,REG_RDI,REG_RSP,REG_RIP,REG_TRAPNO};return reinterpret_cast<uint64_t&>(static_cast<ucontext_t*>(c)->uc_mcontext.gregs[indices[r]]);}
unsigned char* fp(void* c){return reinterpret_cast<unsigned char*>(static_cast<ucontext_t*>(c)->uc_mcontext.fpregs);}
sigset_t& saved_mask(void* c){return static_cast<ucontext_t*>(c)->uc_sigmask;}
int info_number(void* p){return static_cast<siginfo_t*>(p)->si_signo;}
int info_code(void* p){return static_cast<siginfo_t*>(p)->si_code;}
void* info_address(void* p){return static_cast<siginfo_t*>(p)->si_addr;}
#endif
static volatile sig_atomic_t calls,errors;
static uint64_t* expected_output;
static uintptr_t alt_low,alt_high;
static int expected_alt,expected_own,expected_signal,expected_code,expected_trap;
static uintptr_t expected_pc,resume_pc,expected_address;
static uint64_t expected_rax;
static void handler(int signal,void* info,void* ctx){
    if(calls)_exit(70);
    calls=1;
    if(reg(ctx,rip)!=expected_pc)_exit(71);
    if(signal!=expected_signal||info_number(info)!=expected_signal||info_code(info)!=expected_code||reinterpret_cast<uintptr_t>(info_address(info))!=expected_address)errors|=1;
    if(reg(ctx,rax)!=expected_rax||reg(ctx,r10)!=0x123456789abcdef0ull||reg(ctx,rdi)!=reinterpret_cast<uintptr_t>(expected_output))errors|=2;
    if((reg(ctx,rsp)&15)!=8||(reg(ctx,trap)&0xffffffff)!=uint64_t(expected_trap))errors|=4;
    sigset_t mask{};
    if(pthread_sigmask(cordial::native_signal::replace,nullptr,&mask)||sigismember(&mask,expected_signal)!=expected_own||sigismember(&mask,cordial::native_signal::usr2)!=1||sigismember(&saved_mask(ctx),expected_signal)!=0)errors|=8;
    auto* state=fp(ctx);if(!state)_exit(72);
    uint64_t xmm=0;std::memcpy(&xmm,state+160,8);
    if(xmm!=0x0102030405060708ull)errors|=16;
    volatile unsigned char local=0;auto address=reinterpret_cast<uintptr_t>(&local);
    if(int(address>=alt_low&&address<alt_high)!=expected_alt)errors|=32;
#ifndef OMIT_FP_WRITEBACK
    xmm=0x8877665544332211ull;std::memcpy(state+160,&xmm,8);
    uint32_t csr;std::memcpy(&csr,state+24,4);csr=(csr&~0x6000)|0x2000;std::memcpy(state+24,&csr,4);
#endif
#ifndef OMIT_GPR_WRITEBACK
    reg(ctx,rax)=0x1122;reg(ctx,r10)=0x3344;
#endif
    reg(ctx,rip)=resume_pc;
    sigaddset(&saved_mask(ctx),cordial::native_signal::usr1);
}
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL native fault line=%d errno=%d\n",__LINE__,errno);return 1;}}while(0)
int main(){
#ifdef CORDIAL_ORBIS
    FILE* out=std::fopen("/data/cordial-signal-fault-probe.log","w");
#else
    FILE* out=stdout;
#endif
    if(!out)return 1;std::setvbuf(out,nullptr,_IONBF,0);
    auto* buffer=static_cast<unsigned char*>(std::malloc(128*1024+8192));CHECK(buffer);std::memset(buffer,0x5a,128*1024+8192);
    alt_low=reinterpret_cast<uintptr_t>(buffer+4096);alt_high=alt_low+128*1024;
    Stack stack{},old_stack{};stack_set(stack,buffer+4096,128*1024);CHECK(!alternate(&stack,&old_stack));
    for(int kind=0;kind<2;++kind){
    expected_signal=kind?SIGSEGV:SIGILL;expected_code=kind?SEGV_MAPERR:ILL_ILLOPN;expected_trap=kind?14:6;
    expected_pc=reinterpret_cast<uintptr_t>(kind?fixture_bad_read:fixture_illegal);
    resume_pc=reinterpret_cast<uintptr_t>(kind?fixture_read_resume:fixture_resume);
    expected_address=kind?1:expected_pc;expected_rax=kind?1:0x1122334455667788ull;
    Action old{};CHECK(!action(expected_signal,nullptr,&old));
    sigset_t original{},current{};CHECK(!pthread_sigmask(cordial::native_signal::replace,nullptr,&original));
    for(int mode=0;mode<5;++mode){
        calls=0;errors=0;expected_alt=mode&1;expected_own=(mode&2)?0:1;
        current=original;sigdelset(&current,expected_signal);sigdelset(&current,cordial::native_signal::usr1);sigdelset(&current,cordial::native_signal::usr2);
        CHECK(!pthread_sigmask(cordial::native_signal::replace,&current,nullptr));
        Action installed{};install(installed,handler,detailed|(expected_alt?onstack:0)|(expected_own?0:nodefer)|((mode==3)?reset:0));CHECK(!action(expected_signal,&installed,nullptr));
        uint64_t output[5]{};expected_output=output;
        auto mxcsr=_mm_getcsr();if(kind)fixture_segv(output);else fixture_fault(output);auto changed=_mm_getcsr();_mm_setcsr(mxcsr);
        CHECK(!pthread_sigmask(cordial::native_signal::replace,nullptr,&current));
        std::fprintf(out,"FAULT signal=%d mode=%d calls=%d errors=%d rax=%lx r10=%lx xmm=%lx mxcsr=%x\n",expected_signal,mode,calls,errors,output[0],output[1],output[2],changed);
        CHECK(calls==1&&!errors&&output[0]==0x1122&&output[1]==0x3344&&output[2]==0x8877665544332211ull&&(changed&0x6000)==0x2000&&sigismember(&current,cordial::native_signal::usr1)==1);
        CHECK(output[3]==0x55aa55aa55aa55aaull&&output[4]==0x55aa55aa55aa55aaull);
        if(mode==3){Action observed{};CHECK(!action(expected_signal,nullptr,&observed)&&!callback(observed));}
        for(size_t i=0;i<4096;++i)CHECK(buffer[i]==0x5a&&buffer[4096+128*1024+i]==0x5a);
    }
    CHECK(!action(expected_signal,&old,nullptr));CHECK(!pthread_sigmask(cordial::native_signal::replace,&original,nullptr));}
    CHECK(!alternate(&old_stack,nullptr));std::free(buffer);
    std::fprintf(out,"PASS native own-instruction fault GPR/PC/XMM0/MXCSR/mask writeback; normal/alternate stacks and NODEFER/reset\n");return 0;
}
