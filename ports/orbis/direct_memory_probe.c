/* Native diagnostic: real backing, not a replacement for guest mmap semantics. */
#include <orbis/libkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#define PAGE ((size_t)16384)
#define BYTES (((size_t)1<<30)+4*PAGE)
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL direct memory line=%d\n",__LINE__);goto cleanup;}}while(0)
int main(void){
    FILE* out=fopen("/data/cordial-direct-memory-probe.log","w");if(!out)return 1;
    setvbuf(out,NULL,_IONBF,0);
    void* mapped=NULL;off_t physical=0;size_t allocated=0,mapped_bytes=0;
    int passed=0;int32_t rc;
    const size_t total=sceKernelGetDirectMemorySize();
    fprintf(out,"BEGIN direct backing request=%zu total_pool=%zu\n",BYTES,total);
    CHECK(total>=BYTES);
    rc=sceKernelAllocateDirectMemory(0,total,BYTES,PAGE,3,&physical);
    fprintf(out,"allocate rc=0x%x\n",(unsigned)rc);CHECK(rc==0);allocated=BYTES;
    rc=sceKernelMapDirectMemory(&mapped,BYTES,3,0,physical,PAGE);
    fprintf(out,"map rc=0x%x\n",(unsigned)rc);CHECK(rc==0);mapped_bytes=BYTES;
    CHECK(!((uintptr_t)mapped&(PAGE-1)));
    /* Direct memory has no anonymous zero-fill promise: initialize it explicitly.
       Check each entire page after writing, not just a few endpoint bytes. */
    memset(mapped,0,BYTES);
    const size_t words=BYTES/sizeof(uint64_t);volatile uint64_t* data=mapped;
    for(size_t i=0;i<words;i++)CHECK(data[i]==0);
    for(size_t i=0;i<BYTES/PAGE;i++){
        data[i*PAGE/8]=0xc0d1000000000000ULL+i;
        data[(i+1)*PAGE/8-1]=0x5a7e000000000000ULL+i;
    }
    for(size_t i=0;i<BYTES/PAGE;i++){
        CHECK(data[i*PAGE/8]==0xc0d1000000000000ULL+i);
        CHECK(data[(i+1)*PAGE/8-1]==0x5a7e000000000000ULL+i);
    }
    CHECK(sceKernelMprotect((char*)mapped+PAGE,PAGE,1)==0);
    CHECK(data[PAGE/8]==0xc0d1000000000001ULL);
    CHECK(sceKernelMprotect((char*)mapped+PAGE,PAGE,3)==0);
    data[PAGE/8]=42;CHECK(data[PAGE/8]==42);
    fprintf(out,"PASS full zero readback/page patterns/protection transitions\n");
    /* Trim aligned prefix and suffix, retaining a live readable middle. */
    CHECK(sceKernelMunmap(mapped,PAGE)==0);
    mapped=(char*)mapped+PAGE;mapped_bytes-=PAGE;
    CHECK(sceKernelReleaseDirectMemory(physical,PAGE)==0);
    physical+=PAGE;allocated-=PAGE;
    CHECK(sceKernelMunmap((char*)mapped+mapped_bytes-PAGE,PAGE)==0);mapped_bytes-=PAGE;
    CHECK(sceKernelReleaseDirectMemory(physical+allocated-PAGE,PAGE)==0);allocated-=PAGE;
    data=mapped;CHECK(data[0]==42);
    CHECK(data[mapped_bytes/8-1]==0x5a7e000000000000ULL+(BYTES/PAGE-2));
    CHECK(sceKernelMunmap(mapped,mapped_bytes)==0);mapped=NULL;mapped_bytes=0;
    CHECK(sceKernelReleaseDirectMemory(physical,allocated)==0);allocated=0;
    /* Reallocate the original exact physical interval to prove all trims freed. */
    physical-=PAGE;off_t again=-1;
    CHECK(sceKernelAllocateDirectMemory(physical,physical+BYTES,BYTES,PAGE,3,&again)==0);
    allocated=BYTES;CHECK(again==physical);
    CHECK(sceKernelReleaseDirectMemory(physical,allocated)==0);allocated=0;
    fprintf(out,"PASS direct 1GiB backing/readback/protection/partial trim/reallocation; guest mmap integration unverified\n");passed=1;
cleanup:
    if(mapped_bytes&&sceKernelMunmap(mapped,mapped_bytes)){fprintf(out,"FAIL cleanup unmap\n");passed=0;}
    if(allocated&&sceKernelReleaseDirectMemory(physical,allocated)){fprintf(out,"FAIL cleanup physical release\n");passed=0;}
    fclose(out);return passed?0:1;
}
