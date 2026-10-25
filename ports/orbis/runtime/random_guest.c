#define _GNU_SOURCE
#include <stdlib.h>
#include <pthread.h>
#include <errno.h>
#include <stdint.h>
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
int cordial_random_test(void){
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
