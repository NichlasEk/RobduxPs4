#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdint.h>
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
