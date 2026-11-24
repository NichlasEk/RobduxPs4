/* Opt-in synthetic CPU-read comparison. Never changes the application's heap
 * policy or accesses engine/account data. Release every temporary allocation. */
#include <orbis/libkernel.h>
#include <zlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>
#include <sys/mman.h>
static uint64_t read_clock(void){
    struct timespec t;if(clock_gettime(4,&t))return 0;
    return (uint64_t)t.tv_sec*1000000u+t.tv_nsec/1000u;
}
int cordial_memory_read_probe(void){
    FILE* out=fopen("/data/cordial-memory-read.log","w");if(!out)return -1;
    setvbuf(out,NULL,_IONBF,0);
    const size_t bytes=1024*1024;const unsigned repeats=2;
    const int types[]={ORBIS_KERNEL_WB_ONION,ORBIS_KERNEL_WC_GARLIC,ORBIS_KERNEL_WC_GARLIC,ORBIS_KERNEL_WB_ONION};
    unsigned long expected=0;int have_expected=0,passed=1;
    fprintf(out,"MEMORY_READ_BEGIN version=1 synthetic=1 bytes=%zu repeats=%u order=0,3,3,0 heap_policy_unchanged=1\n",bytes,repeats);
    for(unsigned trial=0;trial<4;++trial){
        off_t physical=0;void* base=NULL;
        int alloc=sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),bytes,16384,types[trial],&physical);
        if(alloc){fprintf(out,"MEMORY_READ_FAIL trial=%u allocate=%d\n",trial,alloc);passed=0;break;}
        int map=sceKernelMapDirectMemory(&base,bytes,PROT_READ|PROT_WRITE,0,physical,16384);
        if(map){int release=sceKernelReleaseDirectMemory(physical,bytes);fprintf(out,"MEMORY_READ_FAIL trial=%u map=%d release=%d\n",trial,map,release);passed=0;break;}
        uint32_t* words=base;
        for(size_t i=0;i<bytes/sizeof(*words);++i)words[i]=(uint32_t)i*UINT32_C(1664525)+UINT32_C(1013904223);
        unsigned long initial=crc32(0,base,bytes); // warm call removes lazy table setup
        if(!have_expected){expected=initial;have_expected=1;}
        int matches=initial==expected;uint64_t start=read_clock();
        for(unsigned i=0;i<repeats;++i){unsigned long checksum=crc32(0,base,bytes);matches&=checksum==expected;}
        uint64_t end=read_clock();int unmap=sceKernelMunmap(base,bytes);
        // Do not release backing if unmap failed: never leave a live mapping
        // referring to released physical memory. Kernel teardown owns that case.
        int release=unmap?-1:sceKernelReleaseDirectMemory(physical,bytes);
        fprintf(out,"MEMORY_READ trial=%u type=%d bytes=%zu repeats=%u crc_us=%llu checksum_match=%d unmap=%d release=%d\n",trial,types[trial],bytes,repeats,(unsigned long long)(end>=start?end-start:0),matches,unmap,release);
        if(!matches||!start||end<=start||unmap||release){passed=0;break;}
    }
    fprintf(out,"MEMORY_READ_END passed=%d\n",passed);fclose(out);return passed?0:-1;
}
