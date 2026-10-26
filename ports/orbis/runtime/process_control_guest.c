#define _GNU_SOURCE
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/resource.h>
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#include <sys/prctl.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/ptrace.h>
#include <sys/sysinfo.h>
#include <stddef.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern int cordial_probe_native_tid(void) __attribute__((weak));
extern int cordial_probe_native_nice(void) __attribute__((weak));
static int native_orbis;
static int name_test(void){
    char original[16],native[16];CHECK(!prctl(PR_GET_NAME,original));
    struct {uint64_t before;char name[16];uint64_t after;} out={123,{0},456};
    const char* names[]={"short","12345678901234567890",""};
    for(int i=0;i<3;i++){
        errno=77;CHECK(!prctl(PR_SET_NAME,names[i])&&errno==77);
        memset(out.name,0x5a,16);CHECK(!prctl(PR_GET_NAME,out.name)&&errno==77);
        char expected[16]={0};memcpy(expected,names[i],strnlen(names[i],15));
        CHECK(!memcmp(out.name,expected,16)&&out.before==123&&out.after==456);
        CHECK(!pthread_getname_np(pthread_self(),native,16)&&!strcmp(native,expected));
    }
    errno=77;CHECK(prctl(PR_SET_NAME,(void*)0)==-1&&errno==EFAULT);
    CHECK(prctl(PR_GET_NAME,(void*)0)==-1&&errno==EFAULT);
    CHECK(prctl(-1)==-1&&errno==EINVAL);CHECK(prctl(PR_SET_DUMPABLE)==-1&&errno==EINVAL);
    CHECK(!prctl(PR_SET_NAME,original));return 0;
}
static struct Worker {int tid,ready,release,error;} workers[4];
static void* worker(void* argument){
    struct Worker* w=argument;
    char name[]="control0";name[7]+=(int)(w-workers);
    char readback[16];if(prctl(PR_SET_NAME,name)||prctl(PR_GET_NAME,readback)||strcmp(name,readback))w->error=6;
    errno=77;w->tid=gettid();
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
    int name_result=name_test();if(name_result)return name_result;
    char parent_name[16],parent_after[16];CHECK(!prctl(PR_GET_NAME,parent_name));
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
    CHECK(!prctl(PR_GET_NAME,parent_after)&&!strcmp(parent_name,parent_after));
    return 0;
}

int cordial_waitpid_test(int child,int mode){
    _Static_assert(sizeof(pid_t)==4 && sizeof(int)==4,"Android wait ABI");
    struct {int before;int status;int after;} out={123,0x12345678,456};
    errno=77;
    CHECK(waitpid(child,&out.status,4)==-1 && errno==EINVAL && out.status==0x12345678);
    errno=77;
    int result=waitpid(child,mode==4?0:&out.status,(mode==0||mode==5)?WNOHANG:0);
    CHECK(out.before==123 && out.after==456);
    if(mode==5){CHECK(result==-1 && errno==ENOSYS && out.status==0x12345678);
        errno=77;CHECK(waitpid(child,&out.status,0)==-1 && errno==ENOSYS && out.status==0x12345678);
        errno=77;CHECK(waitpid(child,0,WNOHANG)==-1 && errno==ENOSYS);return 0;}
    if(mode==3){CHECK(result==-1 && errno==ECHILD && out.status==0x12345678);return 0;}
    CHECK(errno==77);
    if(mode==0){CHECK(result==0 && out.status==0x12345678);return 0;}
    CHECK(result==child);
    if(mode==1)CHECK(WIFEXITED(out.status) && WEXITSTATUS(out.status)==42 && !WIFSIGNALED(out.status));
    if(mode==2)CHECK(WIFSIGNALED(out.status) && WTERMSIG(out.status)==SIGTERM && !WCOREDUMP(out.status));
    if(mode==4)CHECK(out.status==0x12345678);
    return 0;
}

int cordial_ptrace_test(int child,long* address,int mode){
    _Static_assert(sizeof(long)==8 && sizeof(pid_t)==4,"Android tracing scalars");
    errno=77;
    if(mode==0){CHECK(ptrace(PTRACE_TRACEME,0,(void*)0,(void*)0)==0 && errno==77);return 0;}
    if(mode==1){
        CHECK(ptrace(PTRACE_PEEKDATA,child,address)==0x123456789abcdefL && errno==77);
        CHECK(ptrace(PTRACE_PEEKDATA,child,address+1)==-1 && errno==77);
        CHECK(ptrace(PTRACE_POKEDATA,child,address,(void*)0x23456789abcdef1L)==0 && errno==77);
        CHECK(ptrace(PTRACE_PEEKDATA,child,address)==0x23456789abcdef1L && errno==77);
        return 0;
    }
    if(mode==2){CHECK(ptrace(PTRACE_CONT,child,(void*)0,(void*)0)==0 && errno==77);return 0;}
    if(mode==3){CHECK(ptrace(PTRACE_PEEKDATA,child,address)==-1 && errno==ESRCH);return 0;}
    if(mode==4){
        long values[2]={123,456};
        CHECK(ptrace(PTRACE_TRACEME,0,(void*)0,(void*)0)==-1 && errno==ENOSYS);
        errno=77;CHECK(ptrace(PTRACE_PEEKDATA,child,values)==-1 && errno==ENOSYS);
        errno=77;CHECK(ptrace(PTRACE_POKEDATA,child,values,(void*)0)==-1 && errno==ENOSYS);
        errno=77;CHECK(ptrace(PTRACE_GETREGS,child,(void*)0,values)==-1 && errno==ENOSYS);
        errno=77;CHECK(ptrace(-1,child,(void*)0,(void*)0)==-1 && errno==ENOSYS);
        CHECK(values[0]==123 && values[1]==456);return 0;
    }
    return -1;
}

int cordial_sysinfo_test(int mode){
    _Static_assert(sizeof(struct sysinfo)==112 && offsetof(struct sysinfo,procs)==80 && offsetof(struct sysinfo,mem_unit)==104,"Android sysinfo layout");
    struct {uint64_t before;struct sysinfo value;uint64_t after;} out;
    memset(&out,0xa5,sizeof(out));errno=77;
    int result=sysinfo(&out.value);
    if(mode==1||mode==3){
        CHECK(result==-1 && errno==(mode==1?ENOSYS:EIO));
        for(size_t i=0;i<sizeof(out);++i)CHECK(((unsigned char*)&out)[i]==0xa5);
    }else{
        CHECK(result==0&&errno==77);
        CHECK(out.before==0xa5a5a5a5a5a5a5a5ULL && out.after==out.before);
        CHECK(out.value.uptime>=0&&out.value.totalram>0&&out.value.mem_unit>0);
        CHECK(out.value.freeram<=out.value.totalram&&out.value.freeswap<=out.value.totalswap);
        unsigned char* raw=(unsigned char*)&out.value;
        for(size_t i=82;i<88;++i)CHECK(raw[i]==0);
        for(size_t i=108;i<112;++i)CHECK(raw[i]==0);
        if(mode==2){
            CHECK(out.value.uptime==0x100000001L);
            for(unsigned i=0;i<3;++i)CHECK(out.value.loads[i]==0x200000001UL+i);
            CHECK(out.value.totalram==0x300000001UL&&out.value.freeram==0x300000000UL);
            CHECK(out.value.sharedram==17&&out.value.bufferram==19);
            CHECK(out.value.totalswap==0x400000001UL&&out.value.freeswap==0x400000000UL);
            CHECK(out.value.procs==60000&&out.value.totalhigh==23&&out.value.freehigh==11&&out.value.mem_unit==4096);
        }
    }
    errno=77;CHECK(sysinfo(0)==-1&&errno==EFAULT);return 0;
}
