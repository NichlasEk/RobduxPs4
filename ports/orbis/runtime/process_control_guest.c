#define _GNU_SOURCE
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/resource.h>
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern int cordial_probe_native_tid(void) __attribute__((weak));
extern int cordial_probe_native_nice(void) __attribute__((weak));
static int native_orbis;
static struct Worker {int tid,ready,release,error;} workers[4];
static void* worker(void* argument){
    struct Worker* w=argument;errno=77;w->tid=gettid();
    if(w->tid<=0||w->tid!=cordial_probe_native_tid()||syscall(SYS_gettid)!=w->tid||errno!=77)w->error=1;
    if(!native_orbis){
        int before=getpriority(PRIO_PROCESS,0);
        if(before< -20||before>=19||before!=cordial_probe_native_nice())w->error=2;
        if(setpriority(PRIO_PROCESS,0,before+1)||getpriority(PRIO_PROCESS,0)!=before+1||cordial_probe_native_nice()!=before+1)w->error=3;
    }else{
        errno=0;if(setpriority(PRIO_PROCESS,0,10)!=-1||errno!=ENOTSUP)w->error=4;
        errno=0;if(getpriority(PRIO_PROCESS,0)!=-1||errno!=ENOTSUP)w->error=5;
    }
    __atomic_store_n(&w->ready,1,__ATOMIC_RELEASE);
    while(!__atomic_load_n(&w->release,__ATOMIC_ACQUIRE))sched_yield();
    return (void*)(uintptr_t)w->error;
}
int cordial_process_control_test(int orbis){
    native_orbis=orbis;CHECK(cordial_probe_native_tid&&cordial_probe_native_nice);
    errno=77;int main_tid=gettid();CHECK(main_tid>0&&main_tid==cordial_probe_native_tid()&&syscall(SYS_gettid)==main_tid&&errno==77);
    CHECK(syscall(SYS_getpid)==getpid()&&syscall(SYS_getppid)==getppid());
    CHECK(syscall(SYS_getuid)==getuid()&&syscall(SYS_geteuid)==geteuid()&&errno==77);
    for(int i=0;i<2;++i){int which=i?-1:3;errno=0;CHECK(setpriority(which,0,0)==-1&&errno==EINVAL);errno=0;CHECK(getpriority(which,0)==-1&&errno==EINVAL);}
    int untouched=123;
    errno=0;CHECK(syscall(LONG_MAX)==-1&&errno==ENOSYS);
    errno=0;CHECK(syscall(-1)==-1&&errno==ENOSYS);
    errno=0;CHECK(syscall(SYS_futex,&untouched,0,123,0,0,0)==-1&&errno==ENOSYS&&untouched==123);
    int initial=orbis?0:cordial_probe_native_nice();
    pthread_t threads[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,worker,&workers[created])){error=1;break;}
    for(int i=0;i<created;++i){while(!__atomic_load_n(&workers[i].ready,__ATOMIC_ACQUIRE))sched_yield();
        if(workers[i].tid==main_tid)error=2;
        for(int j=0;j<i;++j)if(workers[i].tid==workers[j].tid)error=3;
    }
    for(int i=0;i<created;++i)__atomic_store_n(&workers[i].release,1,__ATOMIC_RELEASE);
    for(int i=0;i<created;++i){void* value=0;if(pthread_join(threads[i],&value)||value)error=4;}
    CHECK(!error);CHECK(orbis||cordial_probe_native_nice()==initial);
    return 0;
}
