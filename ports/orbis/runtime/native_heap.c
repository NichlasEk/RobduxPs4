// Native OpenOrbis libc heap growth. The SDK's exponential mmap minimum can
// demand 32/64 MiB for a small allocation from PS4's limited flexible pool.
// Preserve malloc's requested size; bound only speculative extra capacity.
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/mman.h>
void *__expand_heap(size_t *size) {
    const size_t page=16384, minimum=1024*1024;
    size_t requested=*size;
    if(requested>SIZE_MAX/2-page){errno=ENOMEM;return NULL;}
    size_t exact=(requested+page-1)&~(page-1);
    if(!exact)exact=page;
    size_t bytes=exact<minimum?minimum:exact;
    void *p=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    // A nearly full pool may still satisfy the actual request.
    if(p==MAP_FAILED&&bytes!=exact){bytes=exact;p=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);}
    if(p==MAP_FAILED)return NULL;
    *size=bytes;return p;
}
