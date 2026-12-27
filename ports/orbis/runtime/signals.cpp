#include "signals.h"
#include "native_signals.h"
#include "signal_abi.h"
#include "error.h"
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <atomic>
#include <mutex>
#include <cstring>
#include <new>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#else
#include <ucontext.h>
#endif
extern "C" int* cordial_guest_errno();
extern "C" unsigned* cordial_signal_depth();
namespace {
using cordial::signal_abi::Action;
using cordial::signal_abi::Stack;
using cordial::signal_abi::Info;
using cordial::signal_abi::Context;
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
int fail(int error){*cordial_guest_errno()=error;return -1;}
// Common process signals only. RT, STKFLT/PWR and the emulator's sleep signal
// are deliberately unavailable until their native mapping is validated.
int native_number(int guest){
    if(guest<1||guest>31||guest==16||guest==26||guest==30)return -1;
#ifdef CORDIAL_ORBIS
    static constexpr int map[]={0,1,2,3,4,5,6,10,8,9,30,11,31,13,14,15,0,20,19,17,18,21,22,16,24,25,0,27,28,23,0,12};
    return map[guest];
#else
    return guest;
#endif
}
int guest_number(int native){for(int i=1;i<=31;++i)if(native_number(i)==native)return i;return -1;}
bool native_mask(uint64_t guest,sigset_t& native){
    std::memset(&native,0,sizeof(native));auto* bytes=reinterpret_cast<unsigned char*>(&native);
    for(int i=1;i<=64;++i)if(guest&(uint64_t(1)<<(i-1))){int n=native_number(i);if(n<0)return false;bytes[(n-1)/8]|=1u<<((n-1)%8);}
    return true;
}
bool guest_mask(const sigset_t& native,uint64_t& guest){
    guest=0;const auto* bytes=reinterpret_cast<const unsigned char*>(&native);
#ifdef CORDIAL_ORBIS
    constexpr int limit=128;
#else
    // glibc reserves 128 bytes, but Linux defines only 64 signal bits. In a
    // kernel signal frame the remainder must not be read as part of the mask.
    constexpr int limit=64;
#endif
    for(int n=1;n<=limit;++n)if(bytes[(n-1)/8]&(1u<<((n-1)%8))){int g=guest_number(n);if(g<0)return false;guest|=uint64_t(1)<<(g-1);}
    return true;
}
constexpr uint32_t supported_flags=1|2|4|0x08000000u|0x10000000u|0x40000000u|0x80000000u;
#ifdef CORDIAL_ORBIS
struct NativeAction {uintptr_t callback;int flags;uint32_t mask[4];};
struct NativeStack {void* pointer;size_t size;int flags;int padding;};
static_assert(sizeof(NativeAction)==32&&offsetof(NativeAction,mask)==12&&sizeof(NativeStack)==24);
extern "C" int native_action(int,const NativeAction*,NativeAction*) __asm__("sigaction");
extern "C" int native_stack(const NativeStack*,NativeStack*) __asm__("sigaltstack");
uintptr_t callback(const NativeAction& a){return a.callback;}
sigset_t mask(const NativeAction& a){sigset_t m{};static_assert(sizeof(m)==16);std::memcpy(&m,a.mask,16);return m;}
int flags_to_native(uint32_t f){return (f&1?8:0)|(f&2?32:0)|(f&4?64:0)|(f&0x08000000u?1:0)|(f&0x10000000u?2:0)|(f&0x40000000u?16:0)|(f&0x80000000u?4:0);}
uint32_t flags_to_guest(int f){return (f&8?1:0)|(f&32?2:0)|(f&64?4:0)|(f&1?0x08000000u:0)|(f&2?0x10000000u:0)|(f&16?0x40000000u:0)|(f&4?0x80000000u:0);}
void populate(NativeAction& a,uintptr_t fn,uint32_t flags,const sigset_t& m){a={};a.callback=fn;a.flags=flags_to_native(flags);std::memcpy(a.mask,&m,16);}
// Public emulator ABI; physical Orbis layout remains inferred. Only fields
// exercised by the native fault probe are translated here.
uint64_t& word(void* c,size_t offset){return *reinterpret_cast<uint64_t*>(static_cast<char*>(c)+offset);}
static constexpr size_t register_offsets[]={40,48,80,88,96,104,112,120,8,16,72,64,24,56,32,184,160,176};
void context_in(void* raw,Context& c){
    for(size_t i=0;i<18;++i)c.machine.registers[i]=word(raw,64+register_offsets[i]);
    c.machine.registers[18]=word(raw,64+168)&0xffff;
    c.machine.registers[18]|=uint64_t(*reinterpret_cast<uint16_t*>(static_cast<char*>(raw)+64+134))<<16;
    c.machine.registers[18]|=uint64_t(*reinterpret_cast<uint16_t*>(static_cast<char*>(raw)+64+132))<<32;
    c.machine.registers[19]=word(raw,64+152);
    c.machine.registers[20]=word(raw,64+128)&0xffffffff;
    c.machine.registers[22]=word(raw,64+136);
    if(!guest_mask(*static_cast<sigset_t*>(raw),c.mask))_exit(123);
    std::memcpy(c.fp,static_cast<char*>(raw)+320,416);
    // uc_stack follows the public 1152-byte native mcontext and link pointer.
    const auto* s=reinterpret_cast<const NativeStack*>(static_cast<char*>(raw)+1224);
    c.stack={reinterpret_cast<uintptr_t>(s->pointer),(s->flags&1?1:0)|(s->flags&4?2:0),0,s->size};
}
void context_out(const Context& c,void* raw){
    for(size_t i=0;i<18;++i)word(raw,64+register_offsets[i])=c.machine.registers[i];
    sigset_t m{};if(!native_mask(c.mask,m))_exit(126);std::memcpy(raw,&m,sizeof(m));
    if(c.machine.fp)std::memcpy(static_cast<char*>(raw)+320,reinterpret_cast<const void*>(c.machine.fp),416);
}
void info_in(void* raw,Info& info){
    const auto* p=static_cast<const unsigned char*>(raw);int native,code,error;
    std::memcpy(&native,p,4);std::memcpy(&error,p+4,4);std::memcpy(&code,p+8,4);
    info.number=guest_number(native);info.error=error?cordial::guest_error(error,false):0;
    if(code>=0x10001&&code<=0x10007){static constexpr int codes[]={0,-1,-2,-4,-3,128,-6};info.code=codes[code-0x10001];}
    else info.code=code;
    if(info.code<=0){std::memcpy(info.payload,p+12,8);std::memcpy(info.payload+8,p+32,8);}
    else if(info.number==17){std::memcpy(info.payload,p+12,12);}
    else std::memcpy(info.payload,p+24,8);
}
#else
using NativeAction=struct sigaction;
using NativeStack=stack_t;
int native_action(int n,const NativeAction* a,NativeAction* old){return sigaction(n,a,old);}
int native_stack(const NativeStack* s,NativeStack* old){return sigaltstack(s,old);}
uintptr_t callback(const NativeAction& a){return reinterpret_cast<uintptr_t>(a.sa_handler);}
sigset_t mask(const NativeAction& a){return a.sa_mask;}
uint32_t flags_to_guest(int f){return uint32_t(f)&supported_flags;}
void populate(NativeAction& a,uintptr_t fn,uint32_t flags,const sigset_t& m){a={};a.sa_handler=reinterpret_cast<void(*)(int)>(fn);a.sa_flags=flags;a.sa_mask=m;}
void context_in(void* raw,Context& c){
    auto* n=static_cast<ucontext_t*>(raw);std::memcpy(c.machine.registers,n->uc_mcontext.gregs,sizeof(c.machine.registers));
    if(!guest_mask(n->uc_sigmask,c.mask))_exit(123);if(n->uc_mcontext.fpregs)std::memcpy(c.fp,n->uc_mcontext.fpregs,416);
    c.stack={reinterpret_cast<uintptr_t>(n->uc_stack.ss_sp),n->uc_stack.ss_flags,0,n->uc_stack.ss_size};
}
void context_out(const Context& c,void* raw){
    auto* n=static_cast<ucontext_t*>(raw);std::memcpy(n->uc_mcontext.gregs,c.machine.registers,18*8);
    sigset_t m{};if(!native_mask(c.mask,m))_exit(126);n->uc_sigmask=m;
    if(c.machine.fp&&n->uc_mcontext.fpregs)std::memcpy(n->uc_mcontext.fpregs,reinterpret_cast<const void*>(c.machine.fp),416);
}
void info_in(void* raw,Info& info){static_assert(sizeof(siginfo_t)==128);std::memcpy(&info,raw,128);}
#endif
struct Record {Action action;Record* retained;std::atomic<bool> reset{false};};
std::atomic<Record*> records[32]{},callback_records[32]{};
// A kernel delivery selected before a switch to DFL/IGN may still enter the
// trampoline afterwards. Retain its last callable record independently of the
// currently queried disposition; never publish a null/ignore callback there.
static_assert(std::atomic<Record*>::is_always_lock_free);
std::mutex registration;
Record* retained=nullptr;
std::atomic<const char*> crash_log_path{nullptr};
std::atomic<uintptr_t> crash_module_base{0};

bool is_fatal_guest_signal(int guest){
    return guest==4||guest==6||guest==7||guest==8||guest==11;
}

size_t append_str(char* out,size_t cap,size_t pos,const char* s){
    if(!s)return pos;
    while(*s && pos+1<cap)out[pos++]=*s++;
    return pos;
}

size_t append_dec(char* out,size_t cap,size_t pos,int64_t val){
    if(val<0){
        if(pos+1<cap)out[pos++]='-';
        val=-val;
    }
    char tmp[24];size_t n=0;
    uint64_t u=static_cast<uint64_t>(val);
    do{tmp[n++]=char('0'+(u%10));u/=10;}while(u&&n<sizeof(tmp));
    while(n&&pos+1<cap)out[pos++]=tmp[--n];
    return pos;
}

size_t append_hex(char* out,size_t cap,size_t pos,uint64_t val){
    pos=append_str(out,cap,pos,"0x");
    static constexpr char hex[]="0123456789abcdef";
    char tmp[16];size_t n=0;
    do{tmp[n++]=hex[val&0xfu];val>>=4;}while(val&&n<sizeof(tmp));
    while(n&&pos+1<cap)out[pos++]=tmp[--n];
    return pos;
}

void write_crash_log(int guest,const Info* info,const Context* ctx,bool guest_handler){
    const char* path=crash_log_path.load(std::memory_order_acquire);
    if(!path)return;
    int fd=::open(path,O_WRONLY|O_CREAT|O_APPEND,0644);
    if(fd<0)return;
    char buf[384];size_t pos=0;
    pos=append_str(buf,sizeof(buf),pos,"CRASH sig=");
    pos=append_dec(buf,sizeof(buf),pos,guest);
    pos=append_str(buf,sizeof(buf),pos," code=");
    pos=append_dec(buf,sizeof(buf),pos,info?info->code:0);
    uint64_t fault_addr=0;
    if(info)std::memcpy(&fault_addr,info->payload,sizeof(fault_addr));
    pos=append_str(buf,sizeof(buf),pos," addr=");
    pos=append_hex(buf,sizeof(buf),pos,fault_addr);
    // Linux/Android mcontext gregs indices: 10=rbp, 15=rsp, 16=rip.
    uint64_t rip=ctx?ctx->machine.registers[16]:0;
    uint64_t rsp=ctx?ctx->machine.registers[15]:0;
    uint64_t rbp=ctx?ctx->machine.registers[10]:0;
    pos=append_str(buf,sizeof(buf),pos," rip=");
    pos=append_hex(buf,sizeof(buf),pos,rip);
    pos=append_str(buf,sizeof(buf),pos," rsp=");
    pos=append_hex(buf,sizeof(buf),pos,rsp);
    pos=append_str(buf,sizeof(buf),pos," rbp=");
    pos=append_hex(buf,sizeof(buf),pos,rbp);
    uintptr_t base=crash_module_base.load(std::memory_order_acquire);
    if(base && rip>=base && (rip-base)<0x40000000ull){
        pos=append_str(buf,sizeof(buf),pos," libroblox_off=");
        pos=append_hex(buf,sizeof(buf),pos,rip-base);
    }
    pos=append_str(buf,sizeof(buf),pos," guest_handler=");
    pos=append_dec(buf,sizeof(buf),pos,guest_handler?1:0);
    pos=append_str(buf,sizeof(buf),pos,"\n");
    (void)::write(fd,buf,pos);
    ::close(fd);
}

void fallback_crash_handler(int number,void* info,void* raw){
    NativeError preserve;
    int guest=guest_number(number);
    Info translated{};Context context{};
    if(info)info_in(info,translated);
    if(raw)context_in(raw,context);
    write_crash_log(guest>0?guest:number,info?&translated:nullptr,raw?&context:nullptr,false);
    // Reset to SIG_DFL and re-raise so the OS terminates with the real fault.
    NativeAction dfl{};sigset_t empty_mask{};std::memset(&empty_mask,0,sizeof(empty_mask));
    populate(dfl,0,0,empty_mask);
    (void)native_action(number,&dfl,nullptr);
    pthread_kill(pthread_self(),number);
}

unsigned& depth(){auto* p=cordial_signal_depth();if(!p)_exit(127);return *p;}
void trampoline(int number,void* info,void* raw){
    NativeError preserve;
    int guest=guest_number(number);if(guest<1)_exit(124);
    Record* r=callback_records[guest].load(std::memory_order_acquire);if(!r)_exit(125);
    if(r->action.flags&0x80000000u)r->reset.store(true,std::memory_order_release);
    ++depth();
    if(r->action.flags&4){
        Info translated{};info_in(info,translated);Context context{};context_in(raw,context);context.machine.fp=reinterpret_cast<uintptr_t>(context.fp);
        if(is_fatal_guest_signal(guest))write_crash_log(guest,&translated,&context,true);
        reinterpret_cast<void(*)(int,Info*,Context*)>(r->action.callback)(guest,&translated,&context);
        context_out(context,raw);
    }else{
        if(is_fatal_guest_signal(guest)){
            Info translated{};Context context{};
            if(info)info_in(info,translated);
            if(raw)context_in(raw,context);
            write_crash_log(guest,info?&translated:nullptr,raw?&context:nullptr,true);
        }
        reinterpret_cast<void(*)(int)>(r->action.callback)(guest);
    }
    --depth();
}
int sigaction_guest(int signal,const Action* input,Action* previous){
    NativeError preserve;cordial_guest_errno();int n=native_number(signal);
    if(signal<1||signal>64)return fail(22);
    if(n<0)return fail(95);
    Action requested{};sigset_t m{};
    if(input){
        requested=*input;
        if(signal==9||signal==19||requested.callback==UINTPTR_MAX)return fail(22);
        if(requested.flags&~supported_flags)return fail(95);
        // Bionic ignores an unused restorer field. Neither KILL nor STOP can
        // enter a kernel action mask, so logical queries must not retain them.
        requested.restorer=0;
        requested.mask&=~((uint64_t(1)<<8)|(uint64_t(1)<<18));
        if(!native_mask(requested.mask,m))return fail(95);
    }
    if(depth()){
        if(input)return fail(95); // Registration may allocate; never do it inside a callback.
        auto* r=records[signal].load(std::memory_order_acquire);if(!r)return fail(95);if(previous){*previous=r?r->action:Action{};if(r&&r->reset.load(std::memory_order_acquire))previous->callback=0;}return 0;
    }
    std::lock_guard<std::mutex> guard(registration);
    NativeAction before{};if(native_action(n,nullptr,&before))return fail(cordial::guest_error(errno,false));
    Action old{};auto* current=records[signal].load(std::memory_order_acquire);
    uintptr_t native_callback=callback(before);
    const bool is_fallback=(native_callback==reinterpret_cast<uintptr_t>(&fallback_crash_handler));
    if(native_callback==reinterpret_cast<uintptr_t>(&trampoline)&&current)old=current->action;
    else if(is_fallback&&current&&(current->action.callback==0||current->reset.load(std::memory_order_acquire))){old=current->action;old.callback=0;}
    else if(is_fallback){old.callback=0;old.flags=0;old.mask=0;}
    else if(native_callback<=1&&current&&(native_callback==current->action.callback||(!native_callback&&current->reset.load(std::memory_order_acquire)))){old=current->action;old.callback=native_callback;}
    else if(native_callback<=1){old.callback=native_callback;old.flags=flags_to_guest(
#ifdef CORDIAL_ORBIS
        before.flags
#else
        before.sa_flags
#endif
        );if(!guest_mask(mask(before),old.mask))return fail(95);
    }else return fail(95); // Never expose an unrelated native callback as an Android callback.
    if(input){
        auto* next=new(std::nothrow) Record{requested,retained};if(!next)return fail(12);retained=next;
        auto* prior_callback=callback_records[signal].load(std::memory_order_acquire);
        const bool keep_fallback=(requested.callback==0 && crash_log_path.load(std::memory_order_acquire)!=nullptr && is_fatal_guest_signal(signal));
        NativeAction install{};
        if(keep_fallback){
            sigset_t empty_mask{};std::memset(&empty_mask,0,sizeof(empty_mask));
            populate(install,reinterpret_cast<uintptr_t>(&fallback_crash_handler),4u|0x80000000u,empty_mask);
        }else{
            populate(install,requested.callback>1?reinterpret_cast<uintptr_t>(&trampoline):requested.callback,requested.flags|(requested.callback>1?4:0),m);
        }
        if(requested.callback>1)callback_records[signal].store(next,std::memory_order_release);
        records[signal].store(next,std::memory_order_release);
        if(native_action(n,&install,nullptr)){
            records[signal].store(current,std::memory_order_release);callback_records[signal].store(prior_callback,std::memory_order_release);
            return fail(cordial::guest_error(errno,false));
        }
    }
    if(previous)*previous=old;
    return 0;
}
uintptr_t signal_guest(int number,uintptr_t fn){Action a{};a.flags=0x10000000;a.callback=fn;Action old{};return sigaction_guest(number,&a,&old)?UINTPTR_MAX:old.callback;}
int empty(uint64_t* s){if(!s)return fail(22);*s=0;return 0;}
int fill(uint64_t* s){if(!s)return fail(22);*s=UINT64_MAX;return 0;}
int add(uint64_t* s,int n){if(!s||n<1||n>64)return fail(22);*s|=uint64_t(1)<<(n-1);return 0;}
int del(uint64_t* s,int n){if(!s||n<1||n>64)return fail(22);*s&=~(uint64_t(1)<<(n-1));return 0;}
int member(const uint64_t* s,int n){if(!s||n<1||n>64)return fail(22);return (*s>>(n-1))&1;}
int raise_guest(int signal){NativeError preserve;int n=signal?native_number(signal):0;if(signal<0||signal>64)return fail(22);if(n<0)return fail(95);int e=pthread_kill(pthread_self(),n);return e?fail(cordial::guest_error(e,false)):0;}
int thread_mask(int how,const uint64_t* input,uint64_t* previous){
    NativeError preserve;
    int operation=cordial::native_signal::replace;sigset_t requested{},before{};
    if(input){
        if(how<0||how>2)return 22;
        uint64_t bits=*input;
        // Linux ignores attempts to block SIGKILL/SIGSTOP.
        bits&=~((uint64_t(1)<<8)|(uint64_t(1)<<18));
        if(!native_mask(bits,requested))return 95;
        operation=how==0?cordial::native_signal::block:how==1?cordial::native_signal::unblock:cordial::native_signal::replace;
    }
    // Refuse an unrepresentable existing mask before changing the thread.
    if(previous){
        int error=::pthread_sigmask(cordial::native_signal::replace,nullptr,&before);
        if(error)return cordial::guest_error(error,false);
        uint64_t check;if(!guest_mask(before,check))return 95;
    }
    int error=::pthread_sigmask(operation,input?&requested:nullptr,previous?&before:nullptr);
    if(error)return cordial::guest_error(error,false);
    if(previous){uint64_t result;if(!guest_mask(before,result))return 95;*previous=result;}
    return 0;
}
int stack_guest(const Stack* input,Stack* previous){
    NativeError preserve;Stack requested{};NativeStack n{},old{};
    if(input){requested=*input;if(requested.flags&~3)return fail(95);
#ifdef CORDIAL_ORBIS
        n.pointer=reinterpret_cast<void*>(requested.pointer);n.size=requested.size;n.flags=(requested.flags&1?1:0)|(requested.flags&2?4:0);
#else
        n.ss_sp=reinterpret_cast<void*>(requested.pointer);n.ss_size=requested.size;n.ss_flags=requested.flags;
#endif
    }
    if(native_stack(input?&n:nullptr,previous?&old:nullptr))return fail(cordial::guest_error(errno,false));
    if(previous){
#ifdef CORDIAL_ORBIS
        *previous={reinterpret_cast<uintptr_t>(old.pointer),(old.flags&1?1:0)|(old.flags&4?2:0),0,old.size};
#else
        *previous={reinterpret_cast<uintptr_t>(old.ss_sp),old.ss_flags,0,old.ss_size};
#endif
    }
    return 0;
}
}
namespace cordial {
void set_crash_log_module(uintptr_t base){
    crash_module_base.store(base,std::memory_order_release);
}
void install_crash_logger(const char* path){
    crash_log_path.store(path,std::memory_order_release);
    if(!path)return;
    std::lock_guard<std::mutex> guard(registration);
    sigset_t empty_mask{};std::memset(&empty_mask,0,sizeof(empty_mask));
    NativeAction install{};
    populate(install,reinterpret_cast<uintptr_t>(&fallback_crash_handler),4u|0x80000000u,empty_mask);
    static constexpr int fatal_guests[]={4,6,7,8,11};
    for(int g:fatal_guests){
        int n=native_number(g);
        if(n<=0)continue;
        NativeAction before{};
        if(!native_action(n,nullptr,&before) && callback(before)==0){
            (void)native_action(n,&install,nullptr);
        }
    }
}
Symbols signal_symbols(){return {{"pthread_sigmask",reinterpret_cast<void*>(&thread_mask)},{"sigaction",reinterpret_cast<void*>(&sigaction_guest)},{"signal",reinterpret_cast<void*>(&signal_guest)},
 {"sigemptyset",reinterpret_cast<void*>(&empty)},{"sigfillset",reinterpret_cast<void*>(&fill)},{"sigaddset",reinterpret_cast<void*>(&add)},
 {"sigdelset",reinterpret_cast<void*>(&del)},{"sigismember",reinterpret_cast<void*>(&member)},{"raise",reinterpret_cast<void*>(&raise_guest)},
 {"sigaltstack",reinterpret_cast<void*>(&stack_guest)}};}
}
