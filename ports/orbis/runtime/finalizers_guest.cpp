#include <android/set_abort_message.h>
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
extern "C" int __register_atfork(void (*)(),void (*)(),void (*)(),void*);
extern "C" int __cxa_atexit(void (*)(void*),void*,void*);
extern "C" void __cxa_finalize(void*);
extern "C" void cordial_finalizer_event(int);
#ifndef BASE
#define BASE 10
#endif
struct Item {
    int value;
    explicit Item(int v):value(v){cordial_finalizer_event(100+v);}
    ~Item(){cordial_finalizer_event(value);}
};
static Item first(BASE+1),second(BASE+2);
static char one,two;
static int calls[16],count,callback_error;
static void track(void* arg){calls[count++]=static_cast<int>(reinterpret_cast<uintptr_t>(arg));}
static void reenter(void*) {
    track(reinterpret_cast<void*>(4));errno=91;
    if(__cxa_atexit(track,reinterpret_cast<void*>(6),&one))callback_error=1;
    __cxa_finalize(&one);
    if(errno!=91)callback_error=2;
}
static void* finish_worker(void*){__cxa_finalize(&one);return nullptr;}
static void cross_thread(void*) {
    track(reinterpret_cast<void*>(9));pthread_t thread;
    if(pthread_create(&thread,nullptr,finish_worker,nullptr)){callback_error=3;return;}
    if(pthread_join(thread,nullptr))callback_error=4;
}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern "C" int cordial_finalizer_manual_test() {
    count=0;callback_error=0;errno=77;
    CHECK(__cxa_atexit(nullptr,nullptr,&one)==0&&errno==77);
    CHECK(__cxa_atexit(track,reinterpret_cast<void*>(1),&one)==0&&errno==77);
    CHECK(__cxa_atexit(track,reinterpret_cast<void*>(2),&two)==0);
    CHECK(__cxa_atexit(track,reinterpret_cast<void*>(3),&one)==0);
    __cxa_finalize(&one);CHECK(count==2&&calls[0]==3&&calls[1]==1&&errno==77);
    __cxa_finalize(&one);CHECK(count==2);
    __cxa_finalize(&two);CHECK(count==3&&calls[2]==2);
    count=0;CHECK(__cxa_atexit(track,reinterpret_cast<void*>(5),&one)==0);
    CHECK(__cxa_atexit(reenter,nullptr,&one)==0);
    __cxa_finalize(&one);CHECK(count==3&&calls[0]==4&&calls[1]==6&&calls[2]==5&&!callback_error&&errno==91);
    count=0;CHECK(__cxa_atexit(track,reinterpret_cast<void*>(7),&one)==0);
    CHECK(__cxa_atexit(cross_thread,nullptr,&one)==0);
    __cxa_finalize(&one);CHECK(count==2&&calls[0]==9&&calls[1]==7&&!callback_error);
    return 0;
}
static unsigned hits[64],ready;
static void hit(void* arg){__atomic_fetch_add(&hits[reinterpret_cast<uintptr_t>(arg)],1u,__ATOMIC_SEQ_CST);}
static void* concurrent_worker(void* arg) {
    uintptr_t base=reinterpret_cast<uintptr_t>(arg);errno=77;
    for(uintptr_t i=0;i<32;i++)if(__cxa_atexit(hit,reinterpret_cast<void*>(base+i),&one))return reinterpret_cast<void*>(1);
    __atomic_fetch_add(&ready,1u,__ATOMIC_RELEASE);
    while(__atomic_load_n(&ready,__ATOMIC_ACQUIRE)!=2){}
    __cxa_finalize(&one);
    return errno==77?nullptr:reinterpret_cast<void*>(2);
}
extern "C" int cordial_finalizer_threads_test() {
    ready=0;for(auto& n:hits)n=0;
    pthread_t a,b;void *ra,*rb;
    CHECK(pthread_create(&a,nullptr,concurrent_worker,nullptr)==0);
    CHECK(pthread_create(&b,nullptr,concurrent_worker,reinterpret_cast<void*>(32))==0);
    CHECK(pthread_join(a,&ra)==0&&pthread_join(b,&rb)==0&&!ra&&!rb);
    __cxa_finalize(&one);
    for(auto n:hits)CHECK(n==1);
    return 0;
}
static void marker(void* arg){cordial_finalizer_event(static_cast<int>(reinterpret_cast<uintptr_t>(arg)));}
extern "C" int cordial_finalizer_register_global(){return __cxa_atexit(marker,reinterpret_cast<void*>(90),nullptr);}
extern "C" void cordial_finalizer_all(){__cxa_finalize(nullptr);}

// Use the NDK CRT's hidden pthread_atfork wrapper, which supplies this DSO's
// actual __dso_handle to __register_atfork.
static void prepare_fork(){cordial_finalizer_event(300+BASE);}
static void parent_fork(){cordial_finalizer_event(errno==38?400+BASE:-2000);}
static void child_fork(){cordial_finalizer_event(500+BASE);}
struct ForkRegistration {
    ForkRegistration(){
        errno=77;
        if(pthread_atfork(prepare_fork,parent_fork,child_fork)||errno!=77)
            cordial_finalizer_event(-1000);
    }
};
static ForkRegistration fork_registration;

static bool added_late;
static void late_prepare(){track(reinterpret_cast<void*>(1));}
static void late_parent(){track(reinterpret_cast<void*>(2));}
static void never_child(){track(reinterpret_cast<void*>(3));}
static void mutating_prepare(){
    track(reinterpret_cast<void*>(4));
    if(!added_late){
        added_late=true;
        if(__register_atfork(late_prepare,late_parent,never_child,&one))callback_error=5;
    }
}
static void mutating_parent(){
    track(reinterpret_cast<void*>(5));if(errno!=38)callback_error=6;
}
extern "C" int cordial_atfork_test(){
    count=0;callback_error=0;added_late=false;errno=77;
    CHECK(__register_atfork(nullptr,nullptr,nullptr,&one)==0&&errno==77);
    CHECK(__register_atfork(mutating_prepare,mutating_parent,never_child,&one)==0&&errno==77);
    CHECK(system(nullptr)==0&&errno==77&&count==0);
    CHECK(system("exit 0")==-1&&errno==38&&count==0);
    errno=77;CHECK(system("")==-1&&errno==38&&count==0);
    char path[]="/cordial-no-exec-helper",argument[]="unchanged",environment[]="CORDIAL_EXEC_TEST=unchanged";
    char* arguments[]={argument,nullptr};char* env[]={environment,nullptr};
    pid_t before=getpid();
    errno=77;CHECK(execv(path,arguments)==-1&&errno==ENOSYS&&count==0);
    errno=77;CHECK(execve(path,arguments,env)==-1&&errno==ENOSYS&&count==0);
    int (*volatile execute)(const char*,char* const*,char* const*)=execve;
    errno=77;CHECK(execute(nullptr,nullptr,nullptr)==-1&&errno==ENOSYS&&count==0);
    errno=77;CHECK(execv("",arguments)==-1&&errno==ENOSYS&&count==0);
    CHECK(getpid()==before&&!strcmp(path,"/cordial-no-exec-helper")&&!strcmp(argument,"unchanged")&&!strcmp(environment,"CORDIAL_EXEC_TEST=unchanged"));
    CHECK(arguments[0]==argument&&!arguments[1]&&env[0]==environment&&!env[1]);
    CHECK(fork()==-1&&errno==38&&!callback_error);
    CHECK(count==2&&calls[0]==4&&calls[1]==5);
    CHECK(fork()==-1&&errno==38&&!callback_error);
    CHECK(count==6&&calls[2]==1&&calls[3]==4&&calls[4]==5&&calls[5]==2);
    __cxa_finalize(&one);
    CHECK(fork()==-1&&errno==38&&count==6);
    return 0;
}

extern "C" void cordial_abort_test(int variant){
    char message[]="copied %s abort explanation";
    android_set_abort_message(variant==3?nullptr:variant==4?"":message);
    memset(message,'X',sizeof(message)-1);
    android_set_abort_message("must not replace the first message");
    if(variant==1)__assert("android-fixture.cpp",123,"value == 7");
    if(variant==2)__assert2("android-fixture.cpp",456,"guest_function","value != 0");
    abort();
}

static pthread_mutex_t exit_lock = PTHREAD_MUTEX_INITIALIZER;
static void* exit_waiter(void*) { pthread_mutex_lock(&exit_lock); return nullptr; }
extern "C" void cordial_immediate_exit(int status) {
    pthread_t worker;
    if(pthread_mutex_lock(&exit_lock) || pthread_create(&worker,nullptr,exit_waiter,nullptr))
        _exit(98);
    // A live, blocked worker must not keep the process alive.
    _Exit(status);
}

extern "C" const char* cordial_probe_abort_message() __attribute__((weak));
static void* abort_message_worker(void* argument){
    char message[8193];message[0]='0'+(uintptr_t)argument;
    for(unsigned i=1;i<8192;++i)message[i]=(char)('a'+i%26);message[8192]=0;
    errno=77;android_set_abort_message(message);memset(message,'X',8192);
    return errno==77?nullptr:(void*)1;
}
extern "C" int cordial_abort_message_test(){
    CHECK(cordial_probe_abort_message&&!cordial_probe_abort_message());
    pthread_t workers[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&workers[created],nullptr,abort_message_worker,(void*)(uintptr_t)created)){error=1;break;}
    for(int i=0;i<created;++i){void* result=nullptr;if(pthread_join(workers[i],&result)||result)error=2;}
    CHECK(!error);const char* text=cordial_probe_abort_message();
    CHECK(text&&strlen(text)==8192&&text[0]>='0'&&text[0]<='3');
    for(unsigned i=1;i<8192;++i)CHECK(text[i]==(char)('a'+i%26));
    errno=77;android_set_abort_message("replacement");android_set_abort_message(nullptr);
    CHECK(errno==77&&cordial_probe_abort_message()==text&&text[1]=='b');return 0;
}
