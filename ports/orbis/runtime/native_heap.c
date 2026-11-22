// Native OpenOrbis libc arena growth. Preserve musl chunk ownership and reuse,
// but back Orbis arenas with real direct memory instead of the flexible pool.
// Arenas remain owned by musl until process teardown; free returns chunks to bins.
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#include <sys/mman.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#include <string.h>
#include <stdlib.h>
static size_t native_heap_backing;
size_t cordial_native_heap_backed_bytes(void){
    return __atomic_load_n(&native_heap_backing,__ATOMIC_RELAXED);
}
#endif
static void *map_heap(size_t bytes){
#ifdef CORDIAL_ORBIS
    off_t physical=0;
    // CPU-owned heap: physical PS4 CRC reads were 11x faster in WB_ONION.
    if(sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),bytes,16384,ORBIS_KERNEL_WB_ONION,&physical)){
        errno=ENOMEM;return MAP_FAILED;
    }
    void *base=NULL;
    if(sceKernelMapDirectMemory(&base,bytes,PROT_READ|PROT_WRITE,0,physical,16384)){
        if(sceKernelReleaseDirectMemory(physical,bytes))abort();
        errno=ENOMEM;return MAP_FAILED;
    }
    // calloc may rely on fresh arena pages being zero; direct pages promise no such thing.
    memset(base,0,bytes);
    __atomic_fetch_add(&native_heap_backing,bytes,__ATOMIC_RELAXED);
    return base;
#else
    return mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
#endif
}
void *__expand_heap(size_t *size) {
    const size_t page=16384, minimum=1024*1024;
    size_t requested=*size;
    if(requested>SIZE_MAX/2-page){errno=ENOMEM;return NULL;}
    size_t exact=(requested+page-1)&~(page-1);
    if(!exact)exact=page;
    size_t bytes=exact<minimum?minimum:exact;
    void *p=map_heap(bytes);
    // A nearly full pool may still satisfy the actual request.
    if(p==MAP_FAILED&&bytes!=exact){bytes=exact;p=map_heap(bytes);}
    if(p==MAP_FAILED)return NULL;
    *size=bytes;return p;
}
