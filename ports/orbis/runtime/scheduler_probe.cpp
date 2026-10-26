#include "providers.h"
#include <mcpelauncher/linker.h>
#include <atomic>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" int native_scheduler_query(OrbisPthread,int*,int*) __asm__("scePthreadGetschedparam");
#endif
static int cpu_mode=0;
static unsigned cpu_calls=0;
#ifdef CORDIAL_ORBIS
extern "C" int __real_sceKernelGetCurrentCpu();
extern "C" int __wrap_sceKernelGetCurrentCpu(){
    ++cpu_calls;
    if(cpu_mode==1)return 7;
    if(cpu_mode==2)return 0;
    if(cpu_mode==3)return static_cast<int>(0x8002000cu);
    return __real_sceKernelGetCurrentCpu();
}
#else
extern "C" int __real_sched_getcpu();
extern "C" int __wrap_sched_getcpu(){
    ++cpu_calls;
    if(cpu_mode==1)return 7;
    if(cpu_mode==2)return 0;
    if(cpu_mode==3){errno=ENOMEM;return -1;}
    return __real_sched_getcpu();
}
#endif
static std::atomic<unsigned> query_calls{0}, set_calls{0};
static bool inject_set_error=false;
static int native_errno(int value){int saved=errno;if(value>=0)errno=value;return saved;}
#ifdef CORDIAL_ORBIS
extern "C" int __real_scePthreadSetschedparam(OrbisPthread,int,const int*);
extern "C" int __wrap_scePthreadSetschedparam(OrbisPthread thread,int policy,const int* priority){set_calls.fetch_add(1);if(inject_set_error)return static_cast<int>(0x80020001u);return __real_scePthreadSetschedparam(thread,policy,priority);}
#else
extern "C" int __real_pthread_setschedparam(pthread_t,int,const struct sched_param*);
extern "C" int __wrap_pthread_setschedparam(pthread_t thread,int policy,const struct sched_param* priority){set_calls.fetch_add(1);if(inject_set_error)return EPERM;return __real_pthread_setschedparam(thread,policy,priority);}
extern "C" int __real_sched_setscheduler(pid_t,int,const struct sched_param*);
extern "C" int __wrap_sched_setscheduler(pid_t thread,int policy,const struct sched_param* priority){set_calls.fetch_add(1);if(inject_set_error){errno=EPERM;return -1;}return __real_sched_setscheduler(thread,policy,priority);}
#endif
#ifdef CORDIAL_ORBIS
extern "C" int __real_scePthreadGetschedparam(OrbisPthread,int*,int*);
extern "C" int __wrap_scePthreadGetschedparam(OrbisPthread thread,int* policy,int* priority){query_calls.fetch_add(1);return __real_scePthreadGetschedparam(thread,policy,priority);}
#else
extern "C" int __real_pthread_getschedparam(pthread_t,int*,struct sched_param*);
extern "C" int __wrap_pthread_getschedparam(pthread_t thread,int* policy,struct sched_param* priority){query_calls.fetch_add(1);return __real_pthread_getschedparam(thread,policy,priority);}
#endif
static int bad_query(uint64_t,int* policy,int* priority){if(policy)*policy=42;if(priority)*priority=42;return 0;}
static std::atomic<unsigned> queries{0};
static int reference(int* policy,int* priority){int saved=errno,rc;
#ifdef CORDIAL_ORBIS
    rc=native_scheduler_query(scePthreadSelf(),policy,priority);const int platform=1;
#else
    struct sched_param param{};rc=pthread_getschedparam(pthread_self(),policy,&param);*priority=param.sched_priority;const int platform=0;
#endif
    queries.fetch_add(1);errno=saved;return rc?-1:platform;
}
static std::atomic<unsigned> calls{0};
#ifdef CORDIAL_ORBIS
extern "C" void __real_scePthreadYield();
extern "C" void __wrap_scePthreadYield(){calls.fetch_add(1);__real_scePthreadYield();}
#else
static bool inject_error=false;
extern "C" int __real_sched_yield();
extern "C" int __wrap_sched_yield(){
    calls.fetch_add(1);
    if(inject_error){errno=EAGAIN;return -1;}
    return __real_sched_yield();
}
#endif
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-scheduler-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();auto symbols=cordial::libc_symbols();
    symbols["cordial_probe_scheduler_errno"]=reinterpret_cast<void*>(&native_errno);
    symbols["cordial_probe_scheduler_reference"]=reinterpret_cast<void*>(&reference);
    if(std::getenv("CORDIAL_SCHED_QUERY_BAD"))symbols["pthread_getschedparam"]=reinterpret_cast<void*>(&bad_query);
    linker::load_library("libc.so",symbols);
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_scheduler_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL scheduler load %s\n",linker::dlerror());return 1;}
    auto test=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_scheduler_test"));
    unsigned query_before=query_calls.load();unsigned before=calls.load();int result=test?test():-1;unsigned observed=calls.load()-before;
    std::fprintf(output,"%s Android scheduler result=%d native_calls=%u\n",result||observed!=1024?"FAIL":"PASS",result,observed);
    if(result||observed!=1024||queries.load()!=5||query_calls.load()-query_before!=10)return 1;
    std::fprintf(output,"SCHED_QUERY native_calls=%u (5 adapter + 5 reference)\n",query_calls.load()-query_before);
    int policy=0,priority=0;int platform=reference(&policy,&priority);
    std::fprintf(output,"SCHED_QUERY native_policy=%d native_priority=%d orbis=%d guest_queries=5\n",policy,priority,platform);
    // Verify the adapter's direct native errno boundary independently of the
    // guest thread workers. The count wrapper always invokes the real backend.
    auto yield=reinterpret_cast<int(*)()>(symbols.at("sched_yield"));
    errno=1234;if(yield()||errno!=1234)return 1;
#ifndef CORDIAL_ORBIS
    auto failure=reinterpret_cast<int(*)()>(linker::dlsym(guest,"cordial_scheduler_error_test"));
    inject_error=true;errno=1234;result=failure?failure():-1;inject_error=false;
    if(result||errno!=1234)return 1;
    std::fprintf(output,"PASS host injected native yield failure maps EAGAIN and preserves native errno\n");
#endif
    auto set_test=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_scheduler_set_test"));
    errno=1234;unsigned set_before=set_calls.load();result=set_test?set_test(platform):-1;
    int after_policy=0,after_priority=0;
    if(reference(&after_policy,&after_priority)<0 || after_policy!=policy || after_priority!=priority || errno!=1234)return 1;
    unsigned set_count=set_calls.load()-set_before;
    std::fprintf(output,"%s scheduler set-self OTHER result=%d native_set_calls=%u; parent unchanged\n",result||set_count!=2?"FAIL":"PASS",result,set_count);
    if(result||set_count!=2)return 1;
    std::fprintf(output,"PASS sched_getparam normal priority/unsupported native realtime/error-output canaries\n");
    std::fprintf(output,"PASS sched_getscheduler current TID/zero/error paths and policy change readback\n");
    auto setter=reinterpret_cast<int(*)(int,int,const int*)>(symbols.at("sched_setscheduler"));
    auto guest_errno=reinterpret_cast<int*(*)()>(symbols.at("__errno"));
    int normal_priority=0;*guest_errno()=77;errno=1234;inject_set_error=true;
    int refused=setter(0,0,&normal_priority);inject_set_error=false;
    if(refused!=-1 || *guest_errno()!=1 || errno!=1234)return 1;
    if(reference(&after_policy,&after_priority)<0 || after_policy!=policy || after_priority!=priority)return 1;
    std::fprintf(output,"PASS injected native scheduler denial maps EPERM; parent unchanged\n");
    auto pthread_test=reinterpret_cast<int(*)(int)>(linker::dlsym(guest,"cordial_pthread_set_test"));
    set_before=set_calls.load();errno=1234;result=pthread_test?pthread_test(platform):-1;
    set_count=set_calls.load()-set_before;
    if(reference(&after_policy,&after_priority)<0 || after_policy!=policy || after_priority!=priority || errno!=1234)return 1;
    std::fprintf(output,"%s pthread_setschedparam live target/self result=%d native_calls=%u; parent unchanged\n",result||set_count!=2?"FAIL":"PASS",result,set_count);
    if(result||set_count!=2)return 1;
    auto pthread_setter=reinterpret_cast<int(*)(uint64_t,int,const int*)>(symbols.at("pthread_setschedparam"));
    auto self=reinterpret_cast<uint64_t(*)()>(symbols.at("pthread_self"));
    *guest_errno()=77;errno=1234;inject_set_error=true;
    refused=pthread_setter(self(),0,&normal_priority);inject_set_error=false;
    if(refused!=1 || *guest_errno()!=77 || errno!=1234)return 1;
    if(reference(&after_policy,&after_priority)<0 || after_policy!=policy || after_priority!=priority)return 1;
    std::fprintf(output,"PASS pthread_setschedparam direct EPERM; guest/native errno and parent unchanged\n");
    auto cpu_test=reinterpret_cast<int(*)(int,int)>(linker::dlsym(guest,"cordial_cpu_test"));
    if(!cpu_test)return 1;
    for(cpu_mode=1;cpu_mode<=3;++cpu_mode){
        unsigned before_cpu=cpu_calls;errno=1234;
        result=cpu_test(cpu_mode==1?7:cpu_mode==2?0:-1,cpu_mode==3?12:0);
        if(result||errno!=1234||cpu_calls!=before_cpu+1){std::fprintf(output,"FAIL CPU adapter mode=%d result=%d\n",cpu_mode,result);return 1;}
    }
    cpu_mode=0;
#ifdef CORDIAL_ORBIS
    errno=1234;unsigned before_cpu=cpu_calls;result=cpu_test(0,0);
    if(result||errno!=1234||cpu_calls!=before_cpu+1)return 1;
    std::fprintf(output,"PASS native CPU import called; pinned emulator returns constant zero, no CPU placement proof\n");
#else
    cpu_set_t original;
    if(pthread_getaffinity_np(pthread_self(),sizeof(original),&original))return 1;
    int checked=0;bool cpu_ok=true;
    for(int cpu=0;cpu<CPU_SETSIZE && checked<2;++cpu){
        if(!CPU_ISSET(cpu,&original))continue;
        cpu_set_t target;CPU_ZERO(&target);CPU_SET(cpu,&target);
        if(pthread_setaffinity_np(pthread_self(),sizeof(target),&target)){cpu_ok=false;break;}
        errno=1234;unsigned before_cpu=cpu_calls;result=cpu_test(cpu,0);
        if(result||errno!=1234||cpu_calls!=before_cpu+1){cpu_ok=false;break;}
        ++checked;
    }
    int restored=pthread_setaffinity_np(pthread_self(),sizeof(original),&original);
    cpu_set_t after;
    if(restored||pthread_getaffinity_np(pthread_self(),sizeof(after),&after)||!CPU_EQUAL(&original,&after)||!cpu_ok||!checked)return 1;
    std::fprintf(output,"PASS host CPU placement on %d allowed CPUs; original affinity restored\n",checked);
#endif
    std::fprintf(output,"PASS sched_getcpu injected 7/0/ENOMEM; one native call and errno isolation\n");
    if(linker::dlclose(guest))return 1;
    std::fprintf(output,"PASS Android sched_yield invokes native backend 1024 times across four threads; no fairness claim\n");
    if(output!=stdout)std::fclose(output);return 0;
}
