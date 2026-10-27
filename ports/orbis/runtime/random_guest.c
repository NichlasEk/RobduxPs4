#define _GNU_SOURCE
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "../third_party/bionic/random_vectors.inc"
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
_Static_assert(RAND_MAX==2147483647,"Android RAND_MAX");
static int concurrent[1024];
static void* worker(void* arg){
    int id=(int)(uintptr_t)arg;errno=70+id;
    for(int i=0;i<256;++i){long value=i&1?random():rand();if(value<0||value>RAND_MAX)return (void*)1;concurrent[id*256+i]=(int)value;}
    return errno==70+id?0:(void*)2;
}
static int compare(const void* a,const void* b){int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);}
extern int cordial_probe_entropy_control(int) __attribute__((weak));
void cordial_entropy_failure(void){unsigned char byte;arc4random_buf(&byte,1);}
static int entropy_test(void){
    CHECK(cordial_probe_entropy_control);
    size_t sizes[]={0,1,63,64,65,257,4097};unsigned char buffer[4099];
    for(unsigned n=0;n<sizeof(sizes)/sizeof(sizes[0]);++n){
        size_t size=sizes[n];memset(buffer,0xa5,sizeof(buffer));CHECK(!cordial_probe_entropy_control(1));
        errno=77;arc4random_buf(buffer+1,size);CHECK(errno==77);
        CHECK(cordial_probe_entropy_control(0)==(int)((size+63)/64));
        CHECK(buffer[0]==0xa5);for(size_t i=size+1;i<sizeof(buffer);++i)CHECK(buffer[i]==0xa5);
        for(size_t i=0;i<size;++i)CHECK(buffer[i+1]==(unsigned char)(i*37+13));
    }
    CHECK(!cordial_probe_entropy_control(1));errno=77;arc4random_buf(0,0);
    CHECK(errno==77&&!cordial_probe_entropy_control(0));
    for(unsigned flags=0;flags<4;++flags){
        CHECK(!cordial_probe_entropy_control(1));memset(buffer,0xa5,sizeof(buffer));errno=77;
        CHECK(syscall(318,buffer+1,(size_t)257,flags)==257&&errno==77);
        CHECK(cordial_probe_entropy_control(0)==5);
        CHECK(buffer[0]==0xa5&&buffer[258]==0xa5);
        for(size_t i=0;i<257;++i)CHECK(buffer[i+1]==(unsigned char)(i*37+13));
    }
    CHECK(syscall(318,0,(size_t)0,0u)==0);
    CHECK(syscall(318,0,(size_t)1,0u)==-1&&errno==EFAULT);
    CHECK(syscall(318,buffer,(size_t)1,4u)==-1&&errno==EINVAL);
    CHECK(!cordial_probe_entropy_control(2));
    CHECK(syscall(318,buffer,(size_t)1,0u)==-1);
    CHECK(cordial_probe_entropy_control(0)==1);
    unsigned char first[257],second[257];errno=77;
    arc4random_buf(first,sizeof(first));arc4random_buf(second,sizeof(second));
    CHECK(errno==77&&memcmp(first,second,sizeof(first))!=0);return 0;
}
int cordial_random_test(void){
    int entropy=entropy_test();if(entropy)return entropy;
    errno=77;
    for(int i=0;i<128;++i)CHECK(rand()==random_default[i]);
    for(int s=0;s<8;++s){
        srand(random_seeds[s]);
        for(int i=0;i<128;++i)CHECK((i&1?random():rand())==random_vectors[s][i]);
        srandom(random_seeds[s]);
        for(int i=0;i<128;++i)CHECK((i&1?rand():random())==random_vectors[s][i]);
        CHECK(errno==77);
    }
    int serial[1024];srand(12345);for(int i=0;i<1024;++i)serial[i]=rand();
    srand(12345);pthread_t threads[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,worker,(void*)(uintptr_t)created)){error=1;break;}
    for(int i=0;i<created;++i){void* value=0;if(pthread_join(threads[i],&value)||value)error=2;}
    CHECK(!error);
    qsort(serial,1024,sizeof(int),compare);qsort(concurrent,1024,sizeof(int),compare);
    const int* actual=concurrent;for(int i=0;i<1024;++i)CHECK(actual[i]==serial[i]);
    CHECK(errno==77);return 0;
}
