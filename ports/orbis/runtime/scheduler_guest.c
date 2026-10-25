#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdint.h>
static void* work(void* argument){
    int expected=50+(int)(uintptr_t)argument;
    errno=expected;
    for(int i=0;i<256;++i)if(sched_yield()!=0||errno!=expected)return (void*)1;
    return 0;
}
int cordial_scheduler_test(void){
    pthread_t threads[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,work,(void*)(uintptr_t)created)){error=1;break;}
    for(int i=0;i<created;++i){void* value=0;if(pthread_join(threads[i],&value)||value)error=2;}
    return error;
}
int cordial_scheduler_error_test(void){errno=77;return sched_yield()==-1&&errno==EAGAIN?0:1;}
