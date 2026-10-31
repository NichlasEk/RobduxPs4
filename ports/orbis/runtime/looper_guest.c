#include <android/looper.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
extern int cordial_looper_pipe(int*);
extern int cordial_looper_fd_count(void);
extern double cordial_looper_milliseconds(void);
extern void cordial_looper_delay(void);
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static void* wake_worker(void* value){cordial_looper_delay();ALooper_wake(value);ALooper_release(value);return 0;}
static int unused_callback(int fd,int events,void* data){return 1;}
static void* transfer_worker(void* ignored){
    if(ALooper_forThread())return 0;
    ALooper* looper=ALooper_prepare(0);if(!looper)return 0;
    int ends[2];if(cordial_looper_pipe(ends))return 0;
    if(ALooper_addFd(looper,ends[0],9,1,0,0)!=-1)return 0;
    if(ALooper_addFd(looper,ends[0],9,1,unused_callback,0)!=1)return 0;
    if(ALooper_removeFd(looper,ends[0])!=1||close(ends[0])||close(ends[1]))return 0;
    ALooper_acquire(looper);return looper;
}
static int callbacks,callback_error;
static ALooper* current;
static int callback(int fd,int events,void* data){
    char byte;
    if(events!=ALOOPER_EVENT_INPUT||data!=(void*)123||read(fd,&byte,1)!=1||byte!='c')callback_error=1;
    ++callbacks;
    // Replace ourselves while dispatch is outside the lock. Returning zero
    // must remove only the old registration, never this newer generation.
    if(ALooper_addFd(current,fd,42,ALOOPER_EVENT_INPUT,0,(void*)456)!=1)callback_error=2;
    return 0;
}
static int recursive_fd,recursive_write,recursive_error;
static int recursive_callback(int fd,int events,void* data){
    char byte;int ready=-1,bits=0;void* value=0;
    if(read(fd,&byte,1)!=1||byte!='r'||events!=ALOOPER_EVENT_INPUT)recursive_error=1;
    if(ALooper_removeFd(current,fd)!=1||ALooper_addFd(current,recursive_fd,91,1,0,(void*)91)!=1)recursive_error=2;
    if(write(recursive_write,"s",1)!=1)recursive_error=3;
    if(ALooper_pollOnce(0,&ready,&bits,&value)!=91||ready!=recursive_fd||bits!=1||value!=(void*)91)recursive_error=4;
    if(read(recursive_fd,&byte,1)!=1||byte!='s')recursive_error=5;
    return 0;
}
int cordial_looper_test(void){
    int baseline=cordial_looper_fd_count();
    CHECK(!ALooper_forThread());
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_ERROR);
    pthread_t thread;void* transferred=0;
    CHECK(pthread_create(&thread,0,transfer_worker,0)==0);
    CHECK(pthread_join(thread,&transferred)==0&&transferred);
    CHECK(cordial_looper_fd_count()==baseline+2);
    ALooper_wake(transferred); // Thread exited, explicit reference remains live.
    ALooper_release(transferred);
    CHECK(cordial_looper_fd_count()==baseline);
    current=ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    CHECK(current&&ALooper_forThread()==current&&ALooper_prepare(0)==current);
    CHECK(cordial_looper_fd_count()==baseline+2);
    ALooper_acquire(current);ALooper_release(current);
    int fd=99,events=99;void* data=(void*)99;
    CHECK(ALooper_pollOnce(0,&fd,&events,&data)==ALOOPER_POLL_TIMEOUT&&fd==0&&events==0&&!data);
    double start=cordial_looper_milliseconds();
    CHECK(ALooper_pollOnce(50,0,0,0)==ALOOPER_POLL_TIMEOUT);
    CHECK(cordial_looper_milliseconds()-start>=30);
    ALooper_acquire(current);CHECK(pthread_create(&thread,0,wake_worker,current)==0);
    start=cordial_looper_milliseconds();CHECK(ALooper_pollOnce(-1,0,0,0)==ALOOPER_POLL_WAKE);
    CHECK(cordial_looper_milliseconds()-start>=20&&pthread_join(thread,0)==0);
    // Coalesce more wake requests than fit into a pipe without blocking.
    for(int i=0;i<100000;++i)ALooper_wake(current);
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_WAKE);
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_TIMEOUT);
    int a[2],b[2];CHECK(cordial_looper_pipe(a)==0&&cordial_looper_pipe(b)==0);
    CHECK(ALooper_addFd(current,a[0],-1,1,0,0)==-1);
    CHECK(ALooper_addFd(current,-1,3,1,0,0)==-1);
    CHECK(ALooper_addFd(current,a[0],7,1,0,(void*)77)==1);
    CHECK(ALooper_addFd(current,b[0],8,1,0,(void*)88)==1);
    CHECK(write(a[1],"a",1)==1&&write(b[1],"b",1)==1);
    CHECK(ALooper_pollOnce(0,&fd,&events,&data)==7&&fd==a[0]&&events==1&&data==(void*)77);
    CHECK(ALooper_removeFd(current,b[0])==1&&ALooper_removeFd(current,b[0])==0);
    char byte;CHECK(read(a[0],&byte,1)==1&&byte=='a');
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_WAKE); // Stale pending ident 8 is discarded.
    CHECK(read(b[0],&byte,1)==1&&byte=='b'); // Removal does not own/close the descriptor.
    callbacks=callback_error=0;
    CHECK(ALooper_addFd(current,a[0],-1,1,callback,(void*)123)==1);
    CHECK(write(a[1],"cd",2)==2);
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_CALLBACK&&callbacks==1&&!callback_error);
    CHECK(ALooper_pollOnce(0,&fd,&events,&data)==42&&fd==a[0]&&data==(void*)456&&events==1);
    CHECK(read(a[0],&byte,1)==1&&byte=='d'&&callbacks==1);
    CHECK(close(a[1])==0);
    CHECK(ALooper_pollOnce(1000,&fd,&events,&data)==42&&(events&ALOOPER_EVENT_HANGUP));
    CHECK(read(a[0],&byte,1)==0);
    CHECK(close(a[0])==0);
    CHECK(ALooper_pollOnce(0,&fd,&events,&data)==42&&(events&ALOOPER_EVENT_INVALID));
    CHECK(ALooper_removeFd(current,a[0])==1);
    CHECK(close(b[0])==0&&close(b[1])==0);
    CHECK(cordial_looper_fd_count()==baseline+2);
    // Exceed the stack snapshot capacity; all pending responses survive.
    int many[20][2];
    for(int i=0;i<20;++i){CHECK(!cordial_looper_pipe(many[i]));CHECK(ALooper_addFd(current,many[i][0],100+i,1,0,(void*)(uintptr_t)(100+i))==1);CHECK(write(many[i][1],"x",1)==1);}
    for(int i=0;i<20;++i){CHECK(ALooper_pollOnce(0,&fd,&events,&data)==100+i);CHECK(fd==many[i][0]&&events==1&&data==(void*)(uintptr_t)(100+i));CHECK(read(fd,&byte,1)==1&&byte=='x');}
    for(int i=0;i<20;++i){CHECK(ALooper_removeFd(current,many[i][0])==1);CHECK(!close(many[i][0])&&!close(many[i][1]));}
    // Nested polling must not overwrite the outer callback's registration.
    int first[2],second[2];CHECK(!cordial_looper_pipe(first)&&!cordial_looper_pipe(second));
    recursive_fd=second[0];recursive_write=second[1];recursive_error=0;
    CHECK(ALooper_addFd(current,first[0],-1,1,recursive_callback,0)==1);
    CHECK(write(first[1],"r",1)==1);
    CHECK(ALooper_pollOnce(0,0,0,0)==ALOOPER_POLL_CALLBACK&&!recursive_error);
    CHECK(ALooper_removeFd(current,second[0])==1);
    CHECK(!close(first[0])&&!close(first[1])&&!close(second[0])&&!close(second[1]));
    CHECK(cordial_looper_fd_count()==baseline+2);
    return 0;
}
