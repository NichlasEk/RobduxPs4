#define _GNU_SOURCE 1
#include <signal.h>
#include <sys/ucontext.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <setjmp.h>
#include <xmmintrin.h>
_Static_assert(sizeof(struct sigaction)==32&&offsetof(struct sigaction,sa_handler)==8&&offsetof(struct sigaction,sa_mask)==16,"Android action");
_Static_assert(sizeof(ucontext_t)==816&&offsetof(ucontext_t,__fpregs_mem)==304&&offsetof(ucontext_t,uc_sigmask)==296,"Android context");
_Static_assert(sizeof(stack_t)==24&&offsetof(stack_t,ss_flags)==8&&offsetof(stack_t,ss_size)==16,"Android stack");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_signals_state[8];
static volatile sig_atomic_t calls,last,secondary,errors;
static void one(int number){__atomic_store_n(&last,number,__ATOMIC_RELAXED);__atomic_add_fetch(&calls,1,__ATOMIC_RELAXED);errno+=1;}
static void other(int number){last=number;++secondary;}
static void detail(int number,siginfo_t* info,void* raw){
    ++calls;ucontext_t* c=raw;struct sigaction observed={0},forbidden={0};
    if(number!=SIGUSR1||info->si_signo!=SIGUSR1||info->si_code!=SI_TKILL||info->si_pid!=getpid()||!c||c->uc_mcontext.fpregs!=(void*)&c->__fpregs_mem)errors|=1;
    if(sigaction(SIGUSR1,0,&observed)||observed.sa_sigaction!=detail||!(observed.sa_flags&SA_SIGINFO))errors|=2;
    forbidden.sa_handler=one;errno=0;if(sigaction(SIGUSR1,&forbidden,0)!=-1||errno!=ENOTSUP)errors|=4;
    int before=secondary;if(raise(SIGUSR2)||secondary!=before)errors|=8;
    errno=83;
}
static sigjmp_buf jump;
static void jumping(int signal){last=signal;siglongjmp(jump,7);}
static sigjmp_buf inner_jump;
static void inner(int number){
    int value=sigsetjmp(inner_jump,0);if(!value)siglongjmp(inner_jump,9);
    struct sigaction a={.sa_handler=one};errno=0;
    if(value!=9||sigaction(number,&a,0)!=-1||errno!=ENOTSUP)errors|=512;
}
static void bus(int number,siginfo_t* info,void* context){
    if(number!=SIGBUS||info->si_signo!=SIGBUS||info->si_code!=SI_TKILL||info->si_pid!=getpid()||!context)errors|=1024;
    ++calls;
}
static void* worker(void* opaque){
    int id=(int)(intptr_t)opaque;for(int n=0;n<20;++n){errno=id;if(raise(SIGUSR1)||errno!=id+1)return (void*)1;}return 0;
}
extern void guest_fault(uint64_t*);
extern char guest_illegal[],guest_resume[],guest_bad_read[],guest_read_resume[];
extern void guest_segv(uint64_t*);
__asm__(".text\n.p2align 4\n.global guest_fault\n.type guest_fault,@function\nguest_fault:\n"
 "movabs $0x55aa55aa55aa55aa,%r11\nmov %r11,-8(%rsp)\nmov %r11,-128(%rsp)\n"
 "movabs $0x0102030405060708,%rax\nmovq %rax,%xmm0\nmovabs $0x1122334455667788,%rax\n"
 ".global guest_illegal\nguest_illegal:\nud2\n.global guest_resume\nguest_resume:\n"
 "mov %rax,0(%rdi)\nmovq %xmm0,8(%rdi)\nmov -8(%rsp),%r11\nmov %r11,16(%rdi)\nmov -128(%rsp),%r11\nmov %r11,24(%rdi)\nret\n.size guest_fault,.-guest_fault\n");
__asm__(".text\n.p2align 4\n.global guest_segv\n.type guest_segv,@function\nguest_segv:\n"
 "movabs $0x55aa55aa55aa55aa,%r11\nmov %r11,-8(%rsp)\nmov %r11,-128(%rsp)\n"
 "movabs $0x0102030405060708,%rax\nmovq %rax,%xmm0\nmovabs $1,%rax\n"
 ".global guest_bad_read\nguest_bad_read:\nmov (%rax),%rax\n.global guest_read_resume\nguest_read_resume:\n"
 "mov %rax,0(%rdi)\nmovq %xmm0,8(%rdi)\nmov -8(%rsp),%r11\nmov %r11,16(%rdi)\nmov -128(%rsp),%r11\nmov %r11,24(%rdi)\nret\n.size guest_segv,.-guest_segv\n");
static uintptr_t low,high;
static int alternate,phase,fault_signal,fault_code,fault_trap;
static uintptr_t fault_pc,resume_pc,fault_address;
static uint64_t fault_rax;
static unsigned fault_calls;
static void fault(int signal,siginfo_t* info,void* raw){
    if(++fault_calls>8)abort();ucontext_t* c=raw;
    if(c->uc_mcontext.gregs[REG_RIP]!=fault_pc)abort();
    if(signal!=fault_signal||info->si_signo!=fault_signal||info->si_code!=fault_code||(uintptr_t)info->si_addr!=fault_address)errors|=16;
    if(c->uc_mcontext.gregs[REG_RAX]!=fault_rax||(c->uc_mcontext.gregs[REG_TRAPNO]&0xffffffff)!=fault_trap)errors|=32;
    uint64_t value=0;memcpy(&value,&c->uc_mcontext.fpregs->_xmm[0],8);if(value!=0x0102030405060708ull)errors|=64;
    volatile char local=0;uintptr_t here=(uintptr_t)&local;if((here>=low&&here<high)!=alternate)errors|=128;
    if(sigismember(&c->uc_sigmask,SIGUSR2)!=phase)errors|=256;
    if(phase)sigdelset(&c->uc_sigmask,SIGUSR2);else sigaddset(&c->uc_sigmask,SIGUSR2);
    value=0x8877665544332211ull;memcpy(&c->uc_mcontext.fpregs->_xmm[0],&value,8);
    c->uc_mcontext.fpregs->mxcsr=(c->uc_mcontext.fpregs->mxcsr&~0x6000)|0x2000;
    c->uc_mcontext.gregs[REG_RAX]=0x1234;c->uc_mcontext.gregs[REG_RIP]=resume_pc;
}
static int mask_test(void);
int cordial_signals_test(void){
    struct {uint64_t left;sigset_t mask;uint64_t right;} set={0xa5,0,0x5a};
    CHECK(!sigfillset(&set.mask)&&set.mask==UINT64_MAX&&set.left==0xa5&&set.right==0x5a);
    CHECK(!sigemptyset(&set.mask)&&!set.mask);CHECK(!sigaddset(&set.mask,64)&&sigismember(&set.mask,64)==1);CHECK(!sigdelset(&set.mask,64)&&!set.mask);
    errno=77;CHECK(!sigemptyset(&set.mask)&&errno==77);errno=0;CHECK(sigaddset(&set.mask,0)==-1&&errno==EINVAL&&!set.mask);
    struct sigaction original[5],a={0},queried={0};int numbers[]={SIGUSR1,SIGUSR2,SIGILL,SIGSEGV,SIGBUS};
    for(int i=0;i<5;++i)CHECK(!sigaction(numbers[i],0,&original[i]));
    a.sa_handler=one;a.sa_flags=SA_RESTART;CHECK(!sigaction(SIGUSR1,&a,0));
    CHECK(!sigaction(SIGUSR1,0,&queried)&&queried.sa_handler==one&&queried.sa_flags==SA_RESTART&&!queried.sa_restorer);
    calls=0;errno=77;CHECK(!raise(SIGUSR1)&&calls==1&&last==SIGUSR1&&errno==78);
    CHECK(signal(SIGUSR1,SIG_IGN)==one);CHECK(!raise(SIGUSR1)&&calls==1);
    CHECK(signal(SIGUSR2,other)!=SIG_ERR);secondary=0;a=(struct sigaction){0};a.sa_sigaction=detail;a.sa_flags=SA_SIGINFO|SA_RESTART;sigaddset(&a.sa_mask,SIGUSR2);
    CHECK(!sigaction(SIGUSR1,&a,0));calls=0;errors=0;CHECK(!raise(SIGUSR1)&&calls==1&&secondary==1&&!errors&&errno==83);
    a.sa_restorer=(void*)1;sigaddset(&a.sa_mask,SIGKILL);sigaddset(&a.sa_mask,SIGSTOP);
    CHECK(!sigaction(SIGUSR1,&a,0));CHECK(!sigaction(SIGUSR1,0,&queried)&&!queried.sa_restorer&&!sigismember(&queried.sa_mask,SIGKILL)&&!sigismember(&queried.sa_mask,SIGSTOP));
    // Invalid/unsupported input cannot overwrite the caller's output or handler.
    struct sigaction guarded,before;memset(&guarded,0xa5,sizeof(guarded));before=guarded;
    a.sa_flags=0x04000000;a.sa_restorer=(void*)1;errno=0;CHECK(sigaction(SIGUSR1,&a,&guarded)==-1&&errno==ENOTSUP&&!memcmp(&guarded,&before,sizeof(guarded)));
    a.sa_restorer=0;a.sa_flags=0;sigfillset(&a.sa_mask);CHECK(sigaction(SIGUSR1,&a,&guarded)==-1&&errno==ENOTSUP&&!memcmp(&guarded,&before,sizeof(guarded)));
    CHECK(!sigaction(SIGUSR1,0,&queried)&&queried.sa_sigaction==detail);
    errno=0;CHECK(sigaction(SIGKILL,&a,0)==-1&&errno==EINVAL);errno=77;CHECK(!raise(0)&&errno==77);CHECK(raise(-1)==-1&&errno==EINVAL);CHECK(raise(64)==-1&&errno==ENOTSUP);
    CHECK(signal(SIGUSR1,jumping)!=SIG_ERR);int value=sigsetjmp(jump,1);if(!value){raise(SIGUSR1);return __LINE__;}CHECK(value==7&&last==SIGUSR1);
    CHECK(signal(SIGUSR1,inner)!=SIG_ERR);errors=0;CHECK(!raise(SIGUSR1)&&!errors);
    CHECK(signal(SIGUSR1,one)!=SIG_ERR); // Both jump targets restore their own callback depth.
    a=(struct sigaction){0};a.sa_sigaction=bus;a.sa_flags=SA_SIGINFO;CHECK(!sigaction(SIGBUS,&a,0));calls=0;CHECK(!raise(SIGBUS)&&calls==1&&!errors);
    calls=0;pthread_t threads[2];for(int i=0;i<2;++i)CHECK(!pthread_create(&threads[i],0,worker,(void*)(intptr_t)(100+i)));
    for(int i=0;i<2;++i){void* result=(void*)1;CHECK(!pthread_join(threads[i],&result)&&!result);}CHECK(calls==40);
    a=(struct sigaction){0};a.sa_handler=one;a.sa_flags=SA_RESETHAND;CHECK(!sigaction(SIGUSR1,&a,0));calls=0;CHECK(!raise(SIGUSR1)&&calls==1);CHECK(!sigaction(SIGUSR1,0,&queried)&&queried.sa_handler==SIG_DFL);
    static unsigned char area[128*1024+8192];memset(area,0x5a,128*1024+8192);low=(uintptr_t)(area+4096);high=low+128*1024;
    stack_t stack={.ss_sp=area+4096,.ss_size=128*1024},old_stack,read_stack;CHECK(!sigaltstack(&stack,&old_stack));
    memset(&read_stack,0xa5,sizeof(read_stack));CHECK(!sigaltstack(0,&read_stack)&&read_stack.ss_sp==stack.ss_sp&&read_stack.ss_size==stack.ss_size&&!read_stack.ss_flags);
    stack_t saved=read_stack;stack.ss_flags=0x80;errno=0;CHECK(sigaltstack(&stack,&read_stack)==-1&&errno==ENOTSUP&&!memcmp(&saved,&read_stack,sizeof(saved)));stack.ss_flags=0;
    fault_calls=0;errors=0;
    for(int kind=0;kind<2;++kind){
    fault_signal=kind?SIGSEGV:SIGILL;fault_code=kind?SEGV_MAPERR:ILL_ILLOPN;fault_trap=kind?14:6;
    fault_pc=(uintptr_t)(kind?guest_bad_read:guest_illegal);resume_pc=(uintptr_t)(kind?guest_read_resume:guest_resume);
    fault_address=kind?1:fault_pc;fault_rax=kind?1:0x1122334455667788ull;
    for(alternate=0;alternate<2;++alternate){a=(struct sigaction){0};a.sa_sigaction=fault;a.sa_flags=SA_SIGINFO|(alternate?SA_ONSTACK:0);CHECK(!sigaction(fault_signal,&a,0));
        for(phase=0;phase<2;++phase){uint64_t output[4]={0};unsigned csr=_mm_getcsr();if(kind)guest_segv(output);else guest_fault(output);unsigned changed=_mm_getcsr();_mm_setcsr(csr);
            cordial_signals_state[0]=errors;cordial_signals_state[1]=fault_calls;CHECK(!errors&&output[0]==0x1234&&output[1]==0x8877665544332211ull&&(changed&0x6000)==0x2000);
            CHECK(output[2]==0x55aa55aa55aa55aaull&&output[3]==0x55aa55aa55aa55aaull);
            int prior=secondary;if(!phase){CHECK(!raise(SIGUSR2)&&secondary==prior);}else CHECK(secondary==2+kind*2+alternate);
        }
        for(unsigned i=0;i<4096;++i)CHECK(area[i]==0x5a&&area[4096+128*1024+i]==0x5a);
    }
    }
    CHECK(!sigaltstack(&old_stack,0));
    for(int i=0;i<5;++i)CHECK(!sigaction(numbers[i],&original[i],0));
    return mask_test();
}

static volatile sig_atomic_t mask_calls;
static void mask_handler(int signal){if(signal==SIGUSR1)mask_calls++;}
static void* mask_worker(void* unused){
    sigset_t current=0,one=0;sigaddset(&one,SIGUSR1);
    if(pthread_sigmask(999,0,&current)||!sigismember(&current,SIGUSR1))return (void*)1;
    if(pthread_sigmask(SIG_UNBLOCK,&one,0)||raise(SIGUSR1)||mask_calls!=1)return (void*)2;
    if(pthread_sigmask(SIG_BLOCK,&one,0)||raise(SIGUSR1)||mask_calls!=1)return (void*)3;
    if(pthread_sigmask(SIG_UNBLOCK,&one,0)||mask_calls!=2)return (void*)4;
    return 0;
}
static int mask_test(void){
    sigset_t saved=0,one=0,current=0,old=0;
    struct sigaction action={.sa_handler=mask_handler},previous={0};
    CHECK(!sigaction(SIGUSR1,&action,&previous));
    errno=77;CHECK(!pthread_sigmask(999,0,&saved)&&errno==77);
    CHECK(!sigemptyset(&one)&&!sigaddset(&one,SIGUSR1));
    CHECK(!pthread_sigmask(SIG_UNBLOCK,&one,0));mask_calls=0;
    CHECK(!pthread_sigmask(SIG_BLOCK,&one,&old)&&!sigismember(&old,SIGUSR1));
    CHECK(!raise(SIGUSR1)&&!mask_calls);
    pthread_t thread;void* result=0;CHECK(!pthread_create(&thread,0,mask_worker,0));
    CHECK(!pthread_join(thread,&result)&&!result&&mask_calls==2);
    CHECK(!pthread_sigmask(SIG_SETMASK,0,&current)&&sigismember(&current,SIGUSR1));
    errno=77;old=0x1234;CHECK(pthread_sigmask(99,&one,&old)==EINVAL&&errno==77&&old==0x1234);
    sigset_t unsupported=(sigset_t)1<<63;
    CHECK(pthread_sigmask(SIG_BLOCK,&unsupported,&old)==ENOTSUP&&errno==77&&old==0x1234);
    CHECK(!pthread_sigmask(SIG_SETMASK,0,&current)&&sigismember(&current,SIGUSR1)&&mask_calls==2);
    CHECK(!pthread_sigmask(SIG_UNBLOCK,&one,&old)&&sigismember(&old,SIGUSR1)&&mask_calls==3);
    sigset_t uncatchable=0;sigaddset(&uncatchable,SIGKILL);sigaddset(&uncatchable,SIGSTOP);
    CHECK(!pthread_sigmask(SIG_BLOCK,&uncatchable,0));
    CHECK(!pthread_sigmask(SIG_SETMASK,0,&current)&&!sigismember(&current,SIGKILL)&&!sigismember(&current,SIGSTOP));
    // Input and old-mask output may alias: capture the input before copyout.
    current=one;CHECK(!pthread_sigmask(SIG_BLOCK,&current,&current)&&!sigismember(&current,SIGUSR1));
    CHECK(!pthread_sigmask(SIG_SETMASK,&saved,0));CHECK(!sigaction(SIGUSR1,&previous,0));cordial_signals_state[2]=mask_calls;return 0;
}
