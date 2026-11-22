// Large allocations from the audited musl malloc object use __mmap/__munmap.
// Keep its chunk headers and ownership; replace only eligible anonymous backing.
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <orbis/libkernel.h>
struct mapping { void* base; size_t bytes; off_t physical; };
static struct mapping mappings[4096];
static unsigned locked;
static size_t live_bytes;
static void lock(void){while(__atomic_exchange_n(&locked,1,__ATOMIC_ACQUIRE))__asm__ volatile("pause");}
static void unlock(void){__atomic_store_n(&locked,0,__ATOMIC_RELEASE);}
size_t cordial_native_large_heap_bytes(void){return __atomic_load_n(&live_bytes,__ATOMIC_RELAXED);}
void* __real___mmap(void*,size_t,int,int,int,off_t);
int __real___munmap(void*,size_t);
void* __real___mremap(void*,size_t,size_t,int,...);
void* __wrap___mmap(void* address,size_t size,int prot,int flags,int fd,off_t offset){
    if(address||size<131072||prot!=(PROT_READ|PROT_WRITE)||
       flags!=(MAP_PRIVATE|MAP_ANONYMOUS)||fd!=-1||offset)
        return __real___mmap(address,size,prot,flags,fd,offset);
    if(size>SIZE_MAX-16383){errno=ENOMEM;return MAP_FAILED;}
    size_t bytes=(size+16383)&~(size_t)16383;
    lock();unsigned slot=0;while(slot<4096&&mappings[slot].base)++slot;
    if(slot==4096){unlock();errno=ENOMEM;return MAP_FAILED;}
    off_t physical=0;void* base=NULL;
    // CPU-owned heap: physical PS4 CRC reads were 11x faster in WB_ONION.
    if(sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),bytes,16384,ORBIS_KERNEL_WB_ONION,&physical)){
        unlock();errno=ENOMEM;return MAP_FAILED;
    }
    if(sceKernelMapDirectMemory(&base,bytes,prot,0,physical,16384)){
        if(sceKernelReleaseDirectMemory(physical,bytes))abort();
        unlock();errno=ENOMEM;return MAP_FAILED;
    }
    memset(base,0,bytes); // musl calloc trusts fresh mmap pages to be zero.
    mappings[slot]=(struct mapping){base,bytes,physical};
    __atomic_fetch_add(&live_bytes,bytes,__ATOMIC_RELAXED);unlock();return base;
}
int __wrap___munmap(void* address,size_t size){
    lock();
    for(unsigned i=0;i<4096;++i)if(mappings[i].base==address){
        struct mapping m=mappings[i];
        if(!size||size>SIZE_MAX-16383||((size+16383)&~(size_t)16383)!=m.bytes){unlock();errno=EINVAL;return -1;}
        if(sceKernelMunmap(address,m.bytes)){unlock();errno=EINVAL;return -1;}
        // Unmapped pages must not remain charged or be silently reused.
        if(sceKernelReleaseDirectMemory(m.physical,m.bytes))abort();
        mappings[i]=(struct mapping){0};__atomic_fetch_sub(&live_bytes,m.bytes,__ATOMIC_RELAXED);
        unlock();return 0;
    }
    unlock();return __real___munmap(address,size);
}
void* __wrap___mremap(void* address,size_t oldsize,size_t newsize,int flags,...){
    lock();int direct=0;
    for(unsigned i=0;i<4096;++i)if(mappings[i].base==address){direct=1;break;}
    unlock();
    // Musl's audited realloc path handles failure by allocating, copying and
    // freeing. Leave the original mapping intact; never hand it to VM mremap.
    if(direct){errno=ENOMEM;return MAP_FAILED;}
    void* target=NULL;
    if(flags&2){va_list ap;va_start(ap,flags);target=va_arg(ap,void*);va_end(ap);}
    return __real___mremap(address,oldsize,newsize,flags,target);
}
