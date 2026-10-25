#define _GNU_SOURCE
#include <time.h>
#include <sys/time.h>
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(sizeof(struct timespec)==16&&sizeof(struct timeval)==16&&sizeof(clock_t)==8&&CLOCKS_PER_SEC==1000000,"NDK time ABI");
static int64_t ns(struct timespec t){return t.tv_sec*1000000000LL+t.tv_nsec;}
static int valid(struct timespec t){return t.tv_sec>=0&&t.tv_nsec>=0&&t.tv_nsec<1000000000;}
static _Atomic int done;
static int worker_result;
static int64_t worker_cpu;
static void* burn(void* unused){
    (void)unused;struct timespec start={0},now={0},wall={0},limit={0};uint64_t value=1;
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&start)||clock_gettime(CLOCK_MONOTONIC,&wall)){worker_result=1;atomic_store(&done,1);return 0;}
    do{
        for(int i=0;i<100000;++i)value=value*6364136223846793005ULL+1;
        if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&now)||clock_gettime(CLOCK_MONOTONIC,&limit)){worker_result=2;break;}
        if(ns(limit)-ns(wall)>5000000000LL){worker_result=3;break;}
    }while(ns(now)-ns(start)<80000000);
    worker_cpu=ns(now)-ns(start);if(!value)worker_result=4;
    atomic_store(&done,1);return 0;
}
int cordial_clocks_test(int64_t* observations){
    struct {uint64_t before;struct timespec value;uint64_t after;} guarded={0x123456789abcdef0ULL,{0,0},0xfedcba9876543210ULL};
    const int wall_clocks[]={CLOCK_REALTIME,CLOCK_MONOTONIC,CLOCK_REALTIME_COARSE,CLOCK_MONOTONIC_COARSE};
    for(unsigned i=0;i<4;++i){
        errno=77;CHECK(clock_gettime(wall_clocks[i],&guarded.value)==0&&errno==77&&valid(guarded.value));
        CHECK(clock_getres(wall_clocks[i],&guarded.value)==0&&errno==77&&valid(guarded.value)&&ns(guarded.value)>0);
        CHECK(clock_getres(wall_clocks[i],0)==0&&errno==77);
    }
    CHECK(guarded.before==0x123456789abcdef0ULL&&guarded.after==0xfedcba9876543210ULL);
    const int unsupported[]={-1,4,7,8,9,11,INT_MAX};
    for(unsigned i=0;i<sizeof(unsupported)/sizeof(*unsupported);++i){
        guarded.value=(struct timespec){123,456};errno=0;
        CHECK(clock_gettime(unsupported[i],&guarded.value)==-1&&errno==EINVAL&&guarded.value.tv_sec==123&&guarded.value.tv_nsec==456);
        errno=0;CHECK(clock_getres(unsupported[i],0)==-1&&errno==EINVAL);
    }
    struct timespec first,last,left={123,456},request={0,100000000};
    errno=77;CHECK(clock_gettime(CLOCK_REALTIME,&first)==0);observations[0]=ns(first);
    struct {uint64_t before;struct timeval time;struct timezone zone;uint64_t after;} tv={7,{0,0},{123,456},9};
    CHECK(gettimeofday(&tv.time,&tv.zone)==0&&errno==77&&tv.time.tv_usec>=0&&tv.time.tv_usec<1000000);
    CHECK(clock_gettime(CLOCK_REALTIME,&last)==0);
    CHECK(tv.time.tv_sec*1000000000LL+tv.time.tv_usec*1000>=ns(first)-1000&&tv.time.tv_sec*1000000000LL+tv.time.tv_usec*1000<=ns(last));
    CHECK(tv.before==7&&tv.after==9);observations[1]=tv.zone.tz_minuteswest;observations[2]=tv.zone.tz_dsttime;
    CHECK(gettimeofday(0,&tv.zone)==0&&gettimeofday(0,0)==0&&errno==77);
    CHECK(clock_gettime(CLOCK_MONOTONIC,&first)==0&&nanosleep(&request,&left)==0&&errno==77);
    CHECK(left.tv_sec==123&&left.tv_nsec==456&&clock_gettime(CLOCK_MONOTONIC,&last)==0);
    observations[3]=ns(last)-ns(first);CHECK(observations[3]>=100000000&&observations[3]<5000000000LL);
    const struct timespec invalid[]={{-1,0},{0,-1},{0,1000000000}};
    for(unsigned i=0;i<3;++i){errno=0;CHECK(nanosleep(&invalid[i],&left)==-1&&errno==EINVAL&&left.tv_sec==123&&left.tv_nsec==456);}
    request=(struct timespec){LLONG_MAX,0};errno=0;CHECK(nanosleep(&request,&left)==-1&&errno==EOVERFLOW);
    request=(struct timespec){0,0};errno=77;CHECK(nanosleep(&request,&request)==0&&request.tv_sec==0&&request.tv_nsec==0&&errno==77);
    struct timespec process_before,process_after,thread_before,thread_after;
    CHECK(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&process_before)==0&&clock_gettime(CLOCK_THREAD_CPUTIME_ID,&thread_before)==0);
    pthread_t thread;atomic_store(&done,0);worker_result=0;CHECK(pthread_create(&thread,0,burn,0)==0);
    request=(struct timespec){0,10000000};while(!atomic_load(&done))CHECK(nanosleep(&request,0)==0);
    CHECK(pthread_join(thread,0)==0&&!worker_result);
    CHECK(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&process_after)==0&&clock_gettime(CLOCK_THREAD_CPUTIME_ID,&thread_after)==0);
    observations[4]=ns(process_after)-ns(process_before);observations[5]=ns(thread_after)-ns(thread_before);observations[6]=worker_cpu;
    CHECK(worker_cpu>=80000000&&observations[4]>=worker_cpu-5000000&&observations[5]<worker_cpu/2);
    for(int id=2;id<=3;++id)CHECK(clock_getres(id,&guarded.value)==0&&valid(guarded.value)&&ns(guarded.value)>0&&clock_getres(id,0)==0);
    CHECK(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&first)==0);clock_t ticks=clock();CHECK(ticks!=(clock_t)-1&&clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&last)==0);
    CHECK(ticks>=ns(first)/1000&&ticks<=ns(last)/1000);
    pthread_condattr_t attr;pthread_cond_t cond;pthread_mutex_t mutex;
    CHECK(pthread_condattr_init(&attr)==0&&pthread_condattr_setclock(&attr,CLOCK_MONOTONIC)==0&&pthread_cond_init(&cond,&attr)==0&&pthread_mutex_init(&mutex,0)==0);
    CHECK(clock_gettime(CLOCK_MONOTONIC,&first)==0);last=first;last.tv_nsec+=30000000;if(last.tv_nsec>=1000000000){last.tv_nsec-=1000000000;++last.tv_sec;}
    CHECK(pthread_mutex_lock(&mutex)==0);errno=77;CHECK(pthread_cond_timedwait(&cond,&mutex,&last)==ETIMEDOUT&&errno==77);
    CHECK(pthread_mutex_unlock(&mutex)==0&&clock_gettime(CLOCK_MONOTONIC,&last)==0&&ns(last)-ns(first)>=30000000);
    CHECK(pthread_cond_destroy(&cond)==0&&pthread_mutex_destroy(&mutex)==0&&pthread_condattr_destroy(&attr)==0);
    return 0;
}
int cordial_clocks_interrupt_test(void){
    struct timespec request={1,0},remaining={123,456};errno=77;
    CHECK(nanosleep(&request,&remaining)==-1&&errno==EINTR&&valid(remaining)&&ns(remaining)>0&&ns(remaining)<1000000000LL);
    return 0;
}
