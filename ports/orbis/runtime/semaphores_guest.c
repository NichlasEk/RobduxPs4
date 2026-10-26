#include <semaphore.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#include <string.h>
_Static_assert(sizeof(sem_t)==16&&_Alignof(sem_t)==4,"NDK semaphore ABI");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static struct {uint32_t before;sem_t sem;uint32_t after;} work,ack;
static int ready,finished,errors;
static void* consumer(void* unused){
    (void)unused;
    // Independent semaphores are created/destroyed concurrently while peers
    // operate on the shared work/ack objects.
    for(int i=0;i<32;++i){
        sem_t local;
        if(sem_init(&local,0,1)||sem_wait(&local)||sem_post(&local)||sem_trywait(&local)||sem_destroy(&local)){
            __atomic_store_n(&errors,3,__ATOMIC_RELAXED);return 0;
        }
    }
    __atomic_fetch_add(&ready,1,__ATOMIC_RELEASE);
    errno=77;
    for(int i=0;i<128;++i){
        if(sem_wait(&work.sem)||errno!=77){__atomic_store_n(&errors,1,__ATOMIC_RELAXED);break;}
        __atomic_fetch_add(&finished,1,__ATOMIC_RELEASE);
        if(sem_post(&ack.sem)||errno!=77){__atomic_store_n(&errors,2,__ATOMIC_RELAXED);break;}
    }
    return 0;
}
static void pause_short(void){struct timespec t={0,1000000};nanosleep(&t,0);}
int cordial_semaphores_test(void){
    struct {uint32_t before;sem_t sem;uint32_t after;} s;
    s.before=0x12345678;s.after=0x87654321;memset(&s.sem,0xa5,sizeof(s.sem));
    unsigned char untouched[16];memcpy(untouched,&s.sem,16);
    errno=0;CHECK(sem_init(&s.sem,0,0x80000000U)==-1&&errno==EINVAL&&!memcmp(&s.sem,untouched,16));
    errno=0;CHECK(sem_init(&s.sem,1,0)==-1&&errno==ENOSYS&&!memcmp(&s.sem,untouched,16));
    errno=77;CHECK(!sem_init(&s.sem,0,2)&&errno==77);
    CHECK(!sem_trywait(&s.sem)&&!sem_wait(&s.sem)&&errno==77);
    errno=0;CHECK(sem_trywait(&s.sem)==-1&&errno==EAGAIN);
    CHECK(!sem_post(&s.sem)&&!sem_trywait(&s.sem)&&!sem_destroy(&s.sem));
    errno=0;CHECK(sem_post(&s.sem)==-1&&errno==EINVAL);
    CHECK(s.before==0x12345678&&s.after==0x87654321);
    CHECK(!sem_init(&s.sem,0,INT_MAX));errno=0;
    CHECK(sem_post(&s.sem)==-1&&errno==EOVERFLOW);
    CHECK(!sem_trywait(&s.sem)&&!sem_post(&s.sem));errno=0;
    CHECK(sem_post(&s.sem)==-1&&errno==EOVERFLOW&& !sem_destroy(&s.sem));
    work.before=ack.before=0x11223344;work.after=ack.after=0xaabbccdd;
    CHECK(!sem_init(&work.sem,0,0)&&!sem_init(&ack.sem,0,0));
    pthread_t threads[4];int created=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,consumer,0))break;
    CHECK(created==4);
    for(int i=0;i<5000&&__atomic_load_n(&ready,__ATOMIC_ACQUIRE)!=4;++i)pause_short();
    CHECK(__atomic_load_n(&ready,__ATOMIC_ACQUIRE)==4);
    struct timespec delay={0,30000000};CHECK(!nanosleep(&delay,0));
    CHECK(!__atomic_load_n(&finished,__ATOMIC_ACQUIRE));
    CHECK(!sem_post(&work.sem)&&!sem_wait(&ack.sem));
    CHECK(__atomic_load_n(&finished,__ATOMIC_ACQUIRE)==1);
    for(int i=1;i<512;++i)CHECK(!sem_post(&work.sem));
    for(int i=1;i<512;++i)CHECK(!sem_wait(&ack.sem));
    for(int i=0;i<4;++i)CHECK(!pthread_join(threads[i],0));
    CHECK(__atomic_load_n(&finished,__ATOMIC_ACQUIRE)==512&&!errors);
    errno=0;CHECK(sem_trywait(&work.sem)==-1&&errno==EAGAIN);
    errno=0;CHECK(sem_trywait(&ack.sem)==-1&&errno==EAGAIN);
    CHECK(!sem_destroy(&work.sem)&&!sem_destroy(&ack.sem));
    CHECK(work.before==0x11223344&&ack.before==0x11223344&&work.after==0xaabbccdd&&ack.after==0xaabbccdd);
    return 0;
}
