#include <sys/auxv.h>
#include <elf.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <limits.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static unsigned char saved[16];
static uintptr_t random_address,platform_address;
static unsigned long hardware;
extern int cordial_properties_test(void);
static int check(unsigned uid,unsigned euid){
    int properties=cordial_properties_test();if(properties)return 1000+properties;
    errno=77;CHECK(getauxval(AT_PAGESZ)==16384&&errno==77);
    CHECK(getauxval(AT_PAGESZ)==(unsigned)getpagesize());
    CHECK(getauxval(AT_UID)==uid&&getauxval(AT_EUID)==euid&&errno==77);
    CHECK(getauxval(AT_PLATFORM)==platform_address&&!strcmp((const char*)platform_address,"x86_64"));
    CHECK(getauxval(AT_HWCAP)==hardware&&errno==77);
    CHECK(getauxval(AT_HWCAP2)==0&&errno==77);
    CHECK(getauxval(AT_RANDOM)==random_address&&!memcmp((const void*)random_address,saved,16));
    unsigned long absent[]={AT_NULL,AT_IGNORE,AT_PHDR,AT_PHENT,AT_PHNUM,AT_BASE,AT_ENTRY,AT_GID,AT_EGID,AT_CLKTCK,AT_SECURE,AT_EXECFN,AT_SYSINFO_EHDR,ULONG_MAX};
    for(unsigned i=0;i<sizeof(absent)/sizeof(absent[0]);++i){errno=77;CHECK(getauxval(absent[i])==0&&errno==ENOENT);}
    errno=ENOENT;CHECK(getauxval(AT_HWCAP2)==0&&errno==ENOENT);
    return 0;
}
struct Worker {unsigned uid,euid;int result;};
static void* worker(void* argument){struct Worker* w=argument;w->result=0;for(int i=0;i<64&&!w->result;++i)w->result=check(w->uid,w->euid);return 0;}
int cordial_auxiliary_test(unsigned uid,unsigned euid,unsigned long expected){
    errno=77;hardware=getauxval(AT_HWCAP);CHECK(hardware==expected&&errno==77);
    random_address=getauxval(AT_RANDOM);platform_address=getauxval(AT_PLATFORM);
    CHECK(random_address&&platform_address);memcpy(saved,(const void*)random_address,16);
    unsigned any=0;for(int i=0;i<16;++i)any|=saved[i];CHECK(any);
    int result=check(uid,euid);if(result)return result;
    struct Worker w[2]={{uid,euid,-1},{uid,euid,-1}};pthread_t t[2];
    for(int i=0;i<2;++i)CHECK(pthread_create(&t[i],0,worker,&w[i])==0);
    result=check(uid,euid);
    for(int i=0;i<2;++i){CHECK(pthread_join(t[i],0)==0);CHECK(w[i].result==0);}
    return result;
}
