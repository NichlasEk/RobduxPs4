#include <netdb.h>
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
_Static_assert(sizeof(struct hostent)==32&&offsetof(struct hostent,h_addr_list)==24,"Android hostent ABI");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static int ready,release,errors;
static void* slots[4];
static int* error_slots[4];
static int valid(struct hostent* h,const unsigned char* expected){
    if(!h||!h->h_name||!h->h_aliases||h->h_addrtype!=AF_INET||h->h_length!=4||!h->h_addr_list||!h->h_addr_list[0])return 0;
    int count=0;while(count<64&&h->h_addr_list[count]){if(expected&&memcmp(h->h_addr_list[count],expected,4))return 0;++count;}
    return count>0&&count<64;
}
static void* worker(void* arg){
    intptr_t i=(intptr_t)arg;const char* names[]={"127.2.3.4","127.3.4.5","127.4.5.6","127.5.6.7"};
    unsigned char expected[]={127,(unsigned char)(2+i),(unsigned char)(3+i),(unsigned char)(4+i)};
    errno=77;struct hostent* h=gethostbyname(names[i]);
    if(!valid(h,expected)||errno!=77)__atomic_store_n(&errors,1,__ATOMIC_RELAXED);
    slots[i]=h;error_slots[i]=&h_errno;h_errno=100+(int)i;
    __atomic_fetch_add(&ready,1,__ATOMIC_RELEASE);
    while(!__atomic_load_n(&release,__ATOMIC_ACQUIRE)){}
    if(!valid(h,expected)||h_errno!=100+i||errno!=77)__atomic_store_n(&errors,2,__ATOMIC_RELAXED);
    for(int j=0;j<32;++j)if(!valid(gethostbyname(names[i]),expected))__atomic_store_n(&errors,3,__ATOMIC_RELAXED);
    if(!valid(gethostbyname("example.com"),0)||errno!=77)__atomic_store_n(&errors,4,__ATOMIC_RELAXED);
    return 0;
}
int cordial_resolver_test(void){
    unsigned char expected[]={127,2,3,4};errno=77;
    struct hostent* h=gethostbyname("127.2.3.4");CHECK(valid(h,expected)&&errno==77);
    CHECK(!strcmp(h->h_name,"127.2.3.4"));
    int* main_error=&h_errno;h_errno=88;
    pthread_t threads[4];for(int i=0;i<4;++i)CHECK(!pthread_create(threads+i,0,worker,(void*)(intptr_t)i));
    while(__atomic_load_n(&ready,__ATOMIC_ACQUIRE)!=4){}
    int distinct=1;
    for(int i=0;i<4;++i){if(slots[i]==h||error_slots[i]==main_error)distinct=0;
        for(int j=0;j<i;++j)if(slots[i]==slots[j]||error_slots[i]==error_slots[j])distinct=0;}
    __atomic_store_n(&release,1,__ATOMIC_RELEASE);
    for(int i=0;i<4;++i)CHECK(!pthread_join(threads[i],0));
    CHECK(distinct&&!errors&&h_errno==88&&errno==77&&valid(h,expected));
    h=gethostbyname("example.com");CHECK(valid(h,0)&&errno==77);
    h=gethostbyname("cordial-does-not-exist.invalid");CHECK(!h&&h_errno==HOST_NOT_FOUND);
    h=gethostbyname("127.2.3.4");CHECK(valid(h,expected));
    return 0;
}
