#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdint.h>
#include <unistd.h>
extern int cordial_probe_scheduler_reference(int*,int*) __attribute__((weak));
static int query(void){
    if(!cordial_probe_scheduler_reference)return 9;
    int native_policy=0,native_priority=0;
    int orbis=cordial_probe_scheduler_reference(&native_policy,&native_priority);if(orbis<0)return 10;
    struct {int before;struct sched_param parameter;int after;} output={123,{456},789};
    int policy=1234;errno=77;
    int rc=pthread_getschedparam(pthread_self(),&policy,&output.parameter);
    if(errno!=77||output.before!=123||output.after!=789)return 11;
    if(orbis&&native_policy!=2){if(rc!=ENOTSUP||policy!=1234||output.parameter.sched_priority!=456)return 12;}
    else if(rc||policy!=(orbis?0:native_policy)||output.parameter.sched_priority!=(orbis?0:native_priority))return 13;
    policy=1234;output.parameter.sched_priority=456;
    if(pthread_getschedparam(pthread_self(),0,&output.parameter)!=EINVAL||output.parameter.sched_priority!=456||errno!=77)return 14;
    if(pthread_getschedparam(pthread_self(),&policy,0)!=EINVAL||policy!=1234||errno!=77)return 15;
    if(pthread_getschedparam((pthread_t)0,&policy,&output.parameter)!=ESRCH||policy!=1234||output.parameter.sched_priority!=456||errno!=77)return 16;
    return 0;
}
static void* work(void* argument){
    int result=query();if(result)return (void*)(uintptr_t)result;
    int expected=50+(int)(uintptr_t)argument;
    errno=expected;
    for(int i=0;i<256;++i)if(sched_yield()!=0||errno!=expected)return (void*)1;
    return 0;
}
int cordial_scheduler_test(void){
    int result=query();if(result)return result;
    pthread_t threads[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,work,(void*)(uintptr_t)created)){error=1;break;}
    for(int i=0;i<created;++i){void* value=0;if(pthread_join(threads[i],&value)||value)error=2;}
    return error;
}
int cordial_scheduler_error_test(void){errno=77;return sched_yield()==-1&&errno==EAGAIN?0:1;}

extern int cordial_probe_scheduler_errno(int) __attribute__((weak));
static void* set_worker(void* arg){
    if(!cordial_probe_scheduler_errno)return (void*)19;
    int orbis=(int)(uintptr_t)arg;
    int saved=cordial_probe_scheduler_errno(1234);
    struct sched_param parameter={0};
    errno=77;
    if(sched_setscheduler(-1,SCHED_OTHER,&parameter)!=-1 || errno!=EINVAL)return (void*)20;
    if(sched_setscheduler(0,4,&parameter)!=-1 || errno!=EINVAL)return (void*)21;
    int (*volatile setter)(pid_t,int,const struct sched_param*)=sched_setscheduler;
    if(setter(0,SCHED_OTHER,0)!=-1 || errno!=EFAULT)return (void*)33;
    parameter.sched_priority=1;
    if(sched_setscheduler(0,SCHED_OTHER,&parameter)!=-1 || errno!=EINVAL)return (void*)22;
    if(orbis && (sched_setscheduler(0,SCHED_FIFO,&parameter)!=-1 || errno!=ENOTSUP))return (void*)23;
    parameter.sched_priority=0;
    if(orbis && (sched_setscheduler(2147483647,SCHED_OTHER,&parameter)!=-1 || errno!=ENOTSUP))return (void*)24;
    if(orbis && (sched_setscheduler(0,SCHED_RESET_ON_FORK|SCHED_OTHER,&parameter)!=-1 || errno!=ENOTSUP))return (void*)25;
    int old_policy=0,old_priority=0;
    if(cordial_probe_scheduler_reference(&old_policy,&old_priority)<0)return (void*)26;
    errno=77;
    if(sched_getscheduler(-1)!=-1 || errno!=EINVAL)return (void*)34;
    if(orbis && (sched_getscheduler(2147483647)!=-1 || errno!=ENOTSUP))return (void*)35;
    int expected_policy=orbis?(old_policy==1?SCHED_FIFO:old_policy==2?SCHED_OTHER:old_policy==3?SCHED_RR:-1):old_policy;
    errno=77;
    if(expected_policy<0 || sched_getscheduler(0)!=expected_policy || sched_getscheduler(gettid())!=expected_policy || errno!=77)return (void*)36;
    struct {int before;struct sched_param value;int after;} got={123,{456},789};
    errno=77;
    int got_result=sched_getparam(0,&got.value);
    if(orbis && old_policy!=2){if(got_result!=-1 || errno!=ENOTSUP || got.value.sched_priority!=456)return (void*)38;}
    else if(got_result || errno!=77 || got.value.sched_priority!=(orbis?0:old_priority))return (void*)38;
    if(got.before!=123 || got.after!=789)return (void*)39;
    got.value.sched_priority=456;
    if(sched_getparam(-1,&got.value)!=-1 || errno!=EINVAL || got.value.sched_priority!=456)return (void*)42;
    int (*volatile get_parameter)(pid_t,struct sched_param*)=sched_getparam;
    if(get_parameter(0,0)!=-1 || errno!=EFAULT)return (void*)43;
    errno=77;
    if(sched_setscheduler(0,SCHED_OTHER,&parameter) || errno!=77)return (void*)27;
    int policy=-1;parameter.sched_priority=-1;
    if(pthread_getschedparam(pthread_self(),&policy,&parameter) || policy!=SCHED_OTHER || parameter.sched_priority!=0)return (void*)28;
    int native_policy=-1,native_priority=-1;
    if(cordial_probe_scheduler_reference(&native_policy,&native_priority)<0)return (void*)29;
    if(orbis && (native_policy!=2 || native_priority!=(old_policy==2?old_priority:900)))return (void*)30;
    parameter.sched_priority=0;
    if(sched_setscheduler(gettid(),SCHED_OTHER,&parameter) || errno!=77)return (void*)31;
    if(sched_getscheduler(0)!=SCHED_OTHER || sched_getscheduler(gettid())!=SCHED_OTHER || errno!=77)return (void*)37;
    got.value.sched_priority=456;
    if(sched_getparam(gettid(),&got.value) || got.value.sched_priority!=0 || errno!=77 || got.before!=123 || got.after!=789)return (void*)44;
    if(cordial_probe_scheduler_errno(-1)!=1234)return (void*)32;
    cordial_probe_scheduler_errno(saved);return 0;
}
int cordial_scheduler_set_test(int orbis){
    pthread_t thread;
    if(pthread_create(&thread,0,set_worker,(void*)(uintptr_t)orbis))return 40;
    void* result=0;if(pthread_join(thread,&result))return 41;
    return (int)(uintptr_t)result;
}

static struct {int ready,release,error,platform,policy,priority;} setter_state;
static void* pthread_set_worker(void* unused){
    (void)unused;
    setter_state.platform=cordial_probe_scheduler_reference(&setter_state.policy,&setter_state.priority);
    __atomic_store_n(&setter_state.ready,1,__ATOMIC_RELEASE);
    while(!__atomic_load_n(&setter_state.release,__ATOMIC_ACQUIRE))sched_yield();
    int policy=-1,priority=-1;
    if(cordial_probe_scheduler_reference(&policy,&priority)<0 || policy!=(setter_state.platform?2:SCHED_OTHER) || priority!=(setter_state.platform?(setter_state.policy==2?setter_state.priority:900):0))setter_state.error=61;
    struct sched_param parameter={0};errno=77;
    if(pthread_setschedparam(pthread_self(),SCHED_OTHER,&parameter) || errno!=77)setter_state.error=62;
    return 0;
}
int cordial_pthread_set_test(int orbis){
    struct sched_param p={0};errno=77;
    int (*volatile setter)(pthread_t,int,const struct sched_param*)=pthread_setschedparam;
    if(setter(pthread_self(),SCHED_OTHER,0)!=EINVAL || errno!=77)return 50;
    if(setter((pthread_t)0,SCHED_OTHER,&p)!=ESRCH || errno!=77)return 51;
    if(setter(pthread_self(),4,&p)!=EINVAL || errno!=77)return 52;
    p.sched_priority=1;
    if(setter(pthread_self(),SCHED_OTHER,&p)!=EINVAL || errno!=77)return 53;
    if(orbis && (setter(pthread_self(),SCHED_FIFO,&p)!=ENOTSUP || errno!=77))return 54;
    p.sched_priority=0;
    if(orbis && (setter(pthread_self(),SCHED_OTHER|SCHED_RESET_ON_FORK,&p)!=ENOTSUP || errno!=77))return 55;
    pthread_t child;if(pthread_create(&child,0,pthread_set_worker,0))return 56;
    while(!__atomic_load_n(&setter_state.ready,__ATOMIC_ACQUIRE))sched_yield();
    errno=77;int result=setter(child,SCHED_OTHER,&p),error=0;
    if(result || errno!=77)error=57;
    int policy=-1;p.sched_priority=-1;
    if(!error && (pthread_getschedparam(child,&policy,&p) || policy!=SCHED_OTHER || p.sched_priority!=0 || errno!=77))error=58;
    __atomic_store_n(&setter_state.release,1,__ATOMIC_RELEASE);
    if(pthread_join(child,0))return 59;
    return error?error:setter_state.error;
}

int cordial_cpu_test(int expected,int error){
    errno=77;int cpu=sched_getcpu();
    if(cpu!=expected || errno!=(error?error:77))return 70;
    return 0;
}
