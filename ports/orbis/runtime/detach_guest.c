#define _GNU_SOURCE
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
#include <time.h>
#define CHECK(x) do {if(!(x))return __LINE__;} while(0)
extern int cordial_probe_native_detached(uint64_t) __attribute__((weak));
static pthread_key_t key;
static struct Worker {int mode,ready,release,destructed,error;pthread_t id;} workers[4];
static int load(int* p){return __atomic_load_n(p,__ATOMIC_ACQUIRE);}
static void store(int* p,int n){__atomic_store_n(p,n,__ATOMIC_RELEASE);}
static void pause_short(void){struct timespec t={0,1000000};nanosleep(&t,0);}
static int wait_for(int* p){for(int i=0;i<5000;++i){if(load(p))return 1;pause_short();}return 0;}
static void destructor(void* value){
    struct Worker* w=value;
    if(pthread_getspecific(key))store(&w->error,1);
    store(&w->destructed,1);
}
static void* worker(void* arg){
    struct Worker* w=arg;
    errno=77;
    if(pthread_setspecific(key,w))store(&w->error,2);
    if(w->mode==1&&pthread_detach(pthread_self()))store(&w->error,3);
    if(errno!=77)store(&w->error,4);
    store(&w->ready,1);
    if(!wait_for(&w->release))store(&w->error,5);
    if(w->mode==3)pthread_exit((void*)42);
    return (void*)42;
}
int cordial_detach_test(void){
    CHECK(cordial_probe_native_detached);
    struct {uint64_t before;pthread_attr_t attr;uint64_t after;} a={.before=0x12345678,.after=0x87654321};
    CHECK(!pthread_key_create(&key,destructor));
    CHECK(!pthread_attr_init(&a.attr));
    int state=99;CHECK(!pthread_attr_getdetachstate(&a.attr,&state)&&state==PTHREAD_CREATE_JOINABLE);
    CHECK(pthread_attr_setdetachstate(&a.attr,2)==EINVAL);
    CHECK(!pthread_attr_getdetachstate(&a.attr,&state)&&state==PTHREAD_CREATE_JOINABLE);
    CHECK(!pthread_attr_setdetachstate(&a.attr,PTHREAD_CREATE_DETACHED));
    CHECK(!pthread_attr_getdetachstate(&a.attr,&state)&&state==PTHREAD_CREATE_DETACHED);
    for(int i=0;i<4;++i){workers[i].mode=i;CHECK(!pthread_create(&workers[i].id,i==2?&a.attr:0,worker,&workers[i]));}
    CHECK(!pthread_attr_destroy(&a.attr)&&a.before==0x12345678&&a.after==0x87654321);
    state=99;CHECK(pthread_attr_getdetachstate(&a.attr,&state)==EINVAL&&state==99);
    for(int i=0;i<4;++i){
        struct Worker* w=&workers[i];CHECK(wait_for(&w->ready));
        CHECK(cordial_probe_native_detached((uint64_t)w->id)==(i==1||i==2));
        if(i==0||i==3){errno=88;CHECK(!pthread_detach(w->id)&&errno==88);}
        // Query real native state while the thread is held alive. A success stub fails.
        CHECK(cordial_probe_native_detached((uint64_t)w->id)==1);
        pthread_attr_t observed;CHECK(!pthread_getattr_np(w->id,&observed));
        state=99;CHECK(!pthread_attr_getdetachstate(&observed,&state)&&state==PTHREAD_CREATE_DETACHED);
        CHECK(!pthread_attr_destroy(&observed));
    }
    for(int i=0;i<4;++i)store(&workers[i].release,1);
    for(int i=0;i<4;++i)CHECK(wait_for(&workers[i].destructed)&&!load(&workers[i].error));
    // No join or stale handle access after release. Keep DSO/key mapped through
    // process exit: a destructor notification is not proof of native thread death.
    return 0;
}
