#define _GNU_SOURCE
#include "menu_profile.h"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <inttypes.h>
static pthread_barrier_t started,finish;
static unsigned slots[4];
static pthread_mutex_t completed_lock=PTHREAD_MUTEX_INITIALIZER;
static void* worker(void* arg){
    unsigned i=(unsigned)(uintptr_t)arg;
    unsigned slot=cordial_menu_profile_wait_begin();assert(slot);slots[i]=slot;
    cordial_menu_profile_wait_context(slot,100+i,128,0,0);
    pthread_barrier_wait(&started);pthread_barrier_wait(&finish);
    // Separate the producer's delayed notification from delayed resumption.
    usleep(15000);
    // The recorder deliberately drops simultaneous try-lock contention. Keep
    // these four semantic assertions deterministic; overflow is tested below.
    pthread_mutex_lock(&completed_lock);cordial_menu_profile_wait_end(slot,1);pthread_mutex_unlock(&completed_lock);return NULL;
}
int main(void){
    errno=ERANGE;assert(!cordial_menu_profile_begin());assert(!cordial_menu_profile_wait_begin());assert(!cordial_menu_profile_allocator_begin());assert(errno==ERANGE);
    FILE* f=tmpfile();assert(f);cordial_menu_profile_start(f);
    uint64_t start=cordial_menu_profile_begin();assert(start);
    cordial_menu_profile_network(1,start,123,0);
    cordial_menu_profile_network(1,start,-1,EAGAIN);
    cordial_menu_profile_file_read(start,456);
    uint64_t allocation=cordial_menu_profile_allocator_begin();assert(allocation);
    usleep(1000);uint64_t acquired=cordial_menu_profile_clock();usleep(2000);
    cordial_menu_profile_allocator_end(allocation,acquired);
    pthread_t t[4];pthread_barrier_init(&started,NULL,5);pthread_barrier_init(&finish,NULL,5);
    for(unsigned i=0;i<4;++i)assert(!pthread_create(t+i,NULL,worker,(void*)(uintptr_t)i));
    pthread_barrier_wait(&started);usleep(110000);cordial_menu_profile_report(7,9);
    for(unsigned i=0;i<4;++i)cordial_menu_profile_wake_target(slots[i]);
    cordial_menu_profile_wake(4);pthread_barrier_wait(&finish);
    for(unsigned i=0;i<4;++i)pthread_join(t[i],NULL);
    // A later unnotified wait must not inherit the preceding wake metadata.
    unsigned own=cordial_menu_profile_wait_begin();cordial_menu_profile_wake_target(own);cordial_menu_profile_wait_end(own,1);
    own=cordial_menu_profile_wait_begin();cordial_menu_profile_wait_context(own,999,0,1,100000000);
    usleep(110000);cordial_menu_profile_wait_end(own,0);
    usleep(1010000);errno=ERANGE;cordial_menu_profile_report(8,10);assert(errno==ERANGE);
    // Fixed capacity overflows visibly, without blocking writers or allocating.
    for(unsigned i=0;i<270;++i){own=cordial_menu_profile_wait_begin();cordial_menu_profile_wake_target(own);usleep(6000);cordial_menu_profile_wait_end(own,1);}
    cordial_menu_profile_report(9,11);
    rewind(f);char text[200000]={0};assert(fread(text,1,sizeof(text)-1,f)>0);
    assert(strstr(text,"receive=1 calls=2 bytes=123"));assert(strstr(text,"errors=1 again=1"));
    assert(strstr(text,"presentations=7 input_events=9"));assert(strstr(text,"wakes=1 notified=4"));
    assert(strstr(text,"read_calls=1 read_bytes=456"));assert(strstr(text,"alloc_samples=1"));
    unsigned completed=0,timeout=0;char* line=text;
    while(line&&*line){char* end=strchr(line,'\n');if(end)*end=0;
        uint64_t id,thread,tid,key,op,timed,ns,begin,wake,returned,waker,waker_tid;unsigned notified;
        if(sscanf(line,"MENU_WAIT_CHAIN id=%" SCNu64 " thread=%" SCNu64 " tid=%" SCNu64 " key=%" SCNu64 " operation=%" SCNu64 " timed=%" SCNu64 " timeout_ns=%" SCNu64 " start_us=%" SCNu64 " wake_us=%" SCNu64 " return_us=%" SCNu64 " waker=%" SCNu64 " waker_tid=%" SCNu64 " notified=%u",&id,&thread,&tid,&key,&op,&timed,&ns,&begin,&wake,&returned,&waker,&waker_tid,&notified)==13){
            assert(id&&tid&&thread);
            if(key>=100&&key<104){assert(notified&&wake>=begin+100000&&returned>=wake+10000&&tid!=waker_tid&&waker);++completed;}
            if(key==999){assert(!notified&&!wake&&!waker&&!waker_tid&&timed&&ns==100000000);++timeout;}
        }
        if(!end)break;line=end+1;
    }
    assert(completed==4&&timeout==1);
    rewind(f);unsigned dropped=0;char buffer[2048];while(fgets(buffer,sizeof(buffer),f)){uint64_t at,d;if(sscanf(buffer,"MENU_CHAIN_STATUS at_us=%" SCNu64 " dropped=%" SCNu64,&at,&d)==2&&d)dropped=1;}
    assert(dropped);fclose(f);puts("PASS menu profile wait chain, TIDs, wake/return separation, stale-wake reset, overflow, sampled allocator, IO, errno");
}
