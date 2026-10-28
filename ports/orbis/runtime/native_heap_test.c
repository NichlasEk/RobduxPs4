#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/mman.h>
static size_t last_size,calls;
static int exhausted,reject_extra;
static char storage;
static void *test_map(void *address,size_t length,int prot,int flags,int fd,off_t offset){
    assert(!address&&prot==(PROT_READ|PROT_WRITE)&&flags==(MAP_PRIVATE|MAP_ANONYMOUS)&&fd==-1&&!offset);
    last_size=length;++calls;
    if(exhausted||(reject_extra&&length>16384)){errno=ENOMEM;return MAP_FAILED;}
    return &storage;
}
#define mmap test_map
#include "native_heap.c"
#undef mmap
int main(void){
    // Repeated growth never increases speculative capacity exponentially.
    for(unsigned i=0;i<64;++i){size_t n=128;assert(__expand_heap(&n)==&storage&&n==1024*1024&&last_size==n);}
    size_t n=3*1024*1024+1;assert(__expand_heap(&n)==&storage&&n==3*1024*1024+16384);
    reject_extra=1;n=128;size_t before=calls;assert(__expand_heap(&n)==&storage&&n==16384&&calls==before+2);
    exhausted=1;n=128;assert(!__expand_heap(&n)&&n==128&&errno==ENOMEM);
    n=SIZE_MAX;before=calls;assert(!__expand_heap(&n)&&n==SIZE_MAX&&calls==before&&errno==ENOMEM);
    return 0;
}
