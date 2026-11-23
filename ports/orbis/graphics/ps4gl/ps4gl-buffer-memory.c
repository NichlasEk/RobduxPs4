#include "ps4gl-buffer-memory.h"
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <sys/mman.h>
#ifdef __ORBIS__
#include <orbis/libkernel.h>
#endif
/* Keep small records on libc; bulk CPU mirrors must not exhaust PS4's small
 * flexible pool. Header is owned by this allocator and preserves 16-byte alignment. */
typedef union Header {
    struct { size_t mapped; int64_t physical; } value;
    unsigned char alignment[PS4GL_BUFFER_HEADER_BYTES];
} Header;
_Static_assert(sizeof(Header)==PS4GL_BUFFER_HEADER_BYTES,"direct allocation header size");
static size_t direct_bytes;
size_t ps4glBufferDirectBytes(void){return __atomic_load_n(&direct_bytes,__ATOMIC_RELAXED);}
void *ps4glBufferAlloc(size_t bytes){
    size_t capacity=ps4glBufferPageCapacity(bytes);
    if(!capacity){errno=ENOMEM;return NULL;}
    Header *h;
    if(bytes<65536){
        h=malloc(sizeof(*h)+bytes);
        if(h){h->value.mapped=0;h->value.physical=0;return h+1;}
        /* A depleted flexible heap must not block small drawing scratch space
         * when real direct backing is still available. */
    }
    size_t mapped=capacity+sizeof(*h);
#ifdef __ORBIS__
    off_t physical=0;
    /* Texture mirrors and packed records are read back by the CPU before Vulkan upload. */
    if(sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),mapped,PS4GL_BUFFER_PAGE_BYTES,ORBIS_KERNEL_WB_ONION,&physical)){errno=ENOMEM;return NULL;}
    void *base=NULL;
    if(sceKernelMapDirectMemory(&base,mapped,3,0,physical,PS4GL_BUFFER_PAGE_BYTES)){
        if(sceKernelReleaseDirectMemory(physical,mapped))abort();
        errno=ENOMEM;return NULL;
    }
    h=base;h->value.physical=physical;
#else
    h=mmap(NULL,mapped,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(h==MAP_FAILED)return NULL;
    h->value.physical=0;
#endif
    h->value.mapped=mapped;
    __atomic_fetch_add(&direct_bytes,mapped,__ATOMIC_RELAXED);
    return h+1;
}
void *ps4glBufferAllocZero(size_t bytes){
    void *p=ps4glBufferAlloc(bytes);
    if(p)memset(p,0,bytes);
    return p;
}
void ps4glBufferFree(void *pointer){
    if(!pointer)return;
    Header *h=(Header*)pointer-1;
    size_t mapped=h->value.mapped;
    if(!mapped){free(h);return;}
#ifdef __ORBIS__
    off_t physical=h->value.physical;
#endif
    if(munmap(h,mapped))abort();
#ifdef __ORBIS__
    if(sceKernelReleaseDirectMemory(physical,mapped))abort();
#endif
    __atomic_fetch_sub(&direct_bytes,mapped,__ATOMIC_RELAXED);
}
