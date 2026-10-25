#define _GNU_SOURCE
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <locale.h>
extern int posix_strerror(int,char*,size_t) __asm__("strerror_r");
extern char* gnu_strerror(int,char*,size_t) __asm__("__gnu_strerror_r");
extern char* locale_strerror(int,locale_t) __asm__("strerror_l");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
struct Case {int number;const char* text;};
static const struct Case cases[]={
    {0,"Success"},{ENOENT,"No such file or directory"},{EAGAIN,"Try again"},
    {EBADF,"Bad file descriptor"},{EINVAL,"Invalid argument"},
    {EDEADLK,"Resource deadlock would occur"},{ENOSYS,"Function not implemented"},
    {ENOTEMPTY,"Directory not empty"},{ETIMEDOUT,"Connection timed out"},
    {EOPNOTSUPP,"Operation not supported on transport endpoint"},
    {41,"Unknown error 41"},{58,"Unknown error 58"},{134,"Unknown error 134"},
    {-1,"Unknown error -1"},{INT_MIN,"Unknown error -2147483648"},{INT_MAX,"Unknown error 2147483647"}
};
static _Atomic int ready,release;
struct Work {int id,result;char* buffer;};
static const char* expected[]={"Unknown error 1000","Unknown error 1001","Unknown error 1002","Unknown error 1003"};
static void* worker(void* opaque){
    struct Work* work=opaque;errno=100+work->id;work->buffer=strerror(1000+work->id);
    if(strcmp(work->buffer,expected[work->id]))work->result=1;
    atomic_fetch_add(&ready,1);
    struct timespec pause={0,1000000};while(!atomic_load(&release))nanosleep(&pause,0);
    if(strcmp(work->buffer,expected[work->id])||errno!=100+work->id)work->result=2;
    if(strcmp(strerror(EINVAL),"Invalid argument")||strcmp(work->buffer,expected[work->id]))work->result=3;
    return 0;
}
int cordial_error_strings_test(void){
    struct {uint64_t before;char bytes[128];uint64_t after;} b={0x123456789abcdef0ULL,{0},0xfedcba9876543210ULL};
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        const struct Case* c=&cases[i];size_t length=strlen(c->text);errno=77;
        CHECK(!strcmp(strerror(c->number),c->text)&&errno==77);
        CHECK(!strcmp(locale_strerror(c->number,(locale_t)0),c->text)&&errno==77);
        memset(b.bytes,'Q',sizeof(b.bytes));CHECK(posix_strerror(c->number,b.bytes,sizeof(b.bytes))==0&&!strcmp(b.bytes,c->text)&&errno==77);
        CHECK(posix_strerror(c->number,b.bytes,length+1)==0&&!strcmp(b.bytes,c->text)&&errno==77);
        memset(b.bytes,'Q',sizeof(b.bytes));CHECK(posix_strerror(c->number,b.bytes,length)==ERANGE&&!memcmp(b.bytes,c->text,length-1)&&b.bytes[length-1]==0&&b.bytes[length]=='Q'&&errno==77);
        memset(b.bytes,'Q',sizeof(b.bytes));CHECK(posix_strerror(c->number,b.bytes,1)==ERANGE&&b.bytes[0]==0&&b.bytes[1]=='Q'&&errno==77);
        b.bytes[0]='Q';CHECK(posix_strerror(c->number,b.bytes,0)==ERANGE&&b.bytes[0]=='Q'&&errno==77);
        CHECK(posix_strerror(c->number,0,0)==ERANGE&&errno==77);
        CHECK(strerror_r(c->number,b.bytes,sizeof(b.bytes))==b.bytes&&!strcmp(b.bytes,c->text)&&errno==77);
        memset(b.bytes,'Q',sizeof(b.bytes));CHECK(gnu_strerror(c->number,b.bytes,4)==b.bytes&&!memcmp(b.bytes,c->text,3)&&b.bytes[3]==0&&b.bytes[4]=='Q'&&errno==77);
        CHECK(gnu_strerror(c->number,0,0)==0&&errno==77);
        CHECK(b.before==0x123456789abcdef0ULL&&b.after==0xfedcba9876543210ULL);
    }
    char* own=strerror(2000);CHECK(!strcmp(own,"Unknown error 2000"));
    CHECK(!strcmp(strerror(EINVAL),"Invalid argument")&&!strcmp(own,"Unknown error 2000"));
    CHECK(posix_strerror(3000,b.bytes,sizeof(b.bytes))==0&&!strcmp(own,"Unknown error 2000"));
    CHECK(strerror(2001)==own&&!strcmp(own,"Unknown error 2001")&&errno==77);
    pthread_t threads[4];struct Work workers[4]={{0}};int created=0,failure=0;atomic_store(&ready,0);atomic_store(&release,0);
    for(;created<4;++created){workers[created].id=created;if(pthread_create(&threads[created],0,worker,&workers[created]))break;}
    struct timespec pause={0,1000000};int spins=0;
    while(atomic_load(&ready)<created&&++spins<5000)nanosleep(&pause,0);
    if(created!=4||atomic_load(&ready)!=4)failure=1;
    if(!failure){
        for(int i=0;i<4;++i){
            if(workers[i].buffer==own||strcmp(workers[i].buffer,expected[i]))failure=2;
            for(int j=0;j<i;++j)if(workers[i].buffer==workers[j].buffer)failure=3;
        }
        for(int i=0;i<1000;++i)if(strcmp(strerror(2000),"Unknown error 2000"))failure=4;
    }
    atomic_store(&release,1);
    for(int i=0;i<created;++i)if(pthread_join(threads[i],0)||workers[i].result)failure=5;
    CHECK(!failure&&errno==77);return 0;
}
