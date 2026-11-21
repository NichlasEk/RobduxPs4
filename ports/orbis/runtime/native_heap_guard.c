// Opt-in native allocation boundary diagnostic. Guest heap ownership is unchanged.
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#define SLOTS 262144u
#define PAD 32u
#define QUARANTINE_SLOTS 4096u
#define QUARANTINE_BYTES (32u*1024u*1024u)
struct entry {void* user;void* base;size_t bytes;uintptr_t caller,released;unsigned freed;};
static struct entry entries[SLOTS];
static unsigned quarantine[QUARANTINE_SLOTS],quarantine_head,quarantine_count;
static size_t quarantine_bytes;
static unsigned busy,enabled;
static int report_fd=-1;
extern void* __real_malloc(size_t);
extern void* __real_calloc(size_t,size_t);
extern void* __real_realloc(void*,size_t);
extern void __real_free(void*);
extern size_t __real_malloc_usable_size(void*);
extern void* __real_memalign(size_t,size_t);
extern int __real_posix_memalign(void**,size_t,size_t);
extern int __malloc_replaced;
static void lock(void){while(__atomic_exchange_n(&busy,1,__ATOMIC_ACQUIRE))__asm__ volatile("pause");}
static void unlock(void){__atomic_store_n(&busy,0,__ATOMIC_RELEASE);}
static unsigned slot(void*p){return (unsigned)(((uintptr_t)p>>4)*11400714819323198485ull>>(64-18));}
static struct entry* find(void*p){
 unsigned at=slot(p);
 for(unsigned i=0;i<SLOTS;++i){struct entry*e=&entries[(at+i)&(SLOTS-1)];if(e->user==p)return e;if(!e->user)return NULL;}
 return NULL;
}
static void report(const char*kind,struct entry*e,uintptr_t caller,long offset){
 char line[320];int n=snprintf(line,sizeof(line),"HEAP_GUARD kind=%s bytes=%zu allocation_site=0x%llx release_site=0x%llx observed_site=0x%llx offset=%ld\n",kind,e->bytes,(unsigned long long)e->caller,(unsigned long long)e->released,(unsigned long long)caller,offset);
 if(report_fd>=0&&n>0&&n<(int)sizeof(line))write(report_fd,line,(size_t)n);
 abort();
}
static void check(struct entry*e,uintptr_t caller);
static void evict(uintptr_t caller){
 struct entry*e=&entries[quarantine[quarantine_head]];
 check(e,caller);
 unsigned char*p=e->user;
 for(size_t i=0;i<e->bytes;++i)if(p[i]!=0xdd)report("write-after-free",e,caller,(long)i);
 void*base=e->base;quarantine_bytes-=e->bytes;
 *e=(struct entry){.user=(void*)1};
 quarantine_head=(quarantine_head+1)%QUARANTINE_SLOTS;--quarantine_count;
 // The pinned real free cannot call our wrapped malloc/free; its backing
 // registry has a separate lock. Never expose the guarded user pointer.
 __real_free(base);
}
static void check(struct entry*e,uintptr_t caller){
 unsigned char*user=e->user,*base=user-PAD;
 for(unsigned i=0;i<PAD;++i){if(base[i]!=0xa7)report("prefix",e,caller,(long)i-PAD);if(user[e->bytes+i]!=0x5d)report("suffix",e,caller,(long)(e->bytes+i));}
}
void cordial_native_heap_guard_enable(void){
 // libkernel access() can reject an existing app0 file on hardware. Use the
 // same native open path as the successfully loaded package assets.
 int marker=open("/app0/client-native-heap-guard",O_RDONLY);
 if(marker<0)return;
 close(marker);
 report_fd=open("/data/cordial-heap-guard.log",O_WRONLY|O_CREAT|O_TRUNC,0666);
 if(report_fd<0)abort();
 const char msg[]="HEAP_GUARD enabled native boundaries and quarantine=32MiB/4096\n";write(report_fd,msg,sizeof(msg)-1);
 __malloc_replaced=1; // musl helpers must not inspect guarded pointers as chunks.
 __atomic_store_n(&enabled,1,__ATOMIC_RELEASE);
}
static void* aligned(size_t alignment,size_t bytes,uintptr_t caller){
 if(!alignment||(alignment&(alignment-1))){errno=EINVAL;return NULL;}
 if(alignment<16)alignment=16;
 if(alignment>SIZE_MAX-2*PAD||bytes>SIZE_MAX-2*PAD-alignment){errno=ENOMEM;return NULL;}
 unsigned char*base=__real_malloc(bytes+2*PAD+alignment);if(!base)return NULL;
 unsigned char*user=(void*)(((uintptr_t)base+PAD+alignment-1)&~(uintptr_t)(alignment-1));
 memset(user-PAD,0xa7,PAD);memset(user+bytes,0x5d,PAD);
 lock();unsigned at=slot(user);struct entry*empty=NULL;
 for(unsigned i=0;i<SLOTS;++i){struct entry*e=&entries[(at+i)&(SLOTS-1)];if(!e->user||e->user==(void*)1){empty=e;break;}}
 if(empty)*empty=(struct entry){.user=user,.base=base,.bytes=bytes,.caller=caller};unlock();
 if(!empty){__real_free(base);errno=ENOMEM;return NULL;}return user;
}
void* cordial_guard_malloc(size_t bytes,uintptr_t caller){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_malloc(bytes);
 return aligned(16,bytes,caller);
}
void* __wrap_memalign(size_t alignment,size_t bytes){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_memalign(alignment,bytes);
 return aligned(alignment,bytes,(uintptr_t)__builtin_return_address(0));
}
void* __wrap___memalign(size_t alignment,size_t bytes){return __wrap_memalign(alignment,bytes);}
int __wrap_posix_memalign(void**out,size_t alignment,size_t bytes){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_posix_memalign(out,alignment,bytes);
 if(!out||alignment<sizeof(void*)||(alignment&(alignment-1)))return EINVAL;
 int saved=errno;void*p=aligned(alignment,bytes,(uintptr_t)__builtin_return_address(0));int error=p?0:errno;errno=saved;if(p)*out=p;return error;
}
void* __wrap_aligned_alloc(size_t alignment,size_t bytes){
 if(!alignment||(alignment&(alignment-1))||bytes%alignment){errno=EINVAL;return NULL;}
 return __wrap_memalign(alignment,bytes);
}
void __wrap_free(void*p){
 if(!p)return;
 lock();struct entry*e=find(p);void*base=p;
 if(e){
  uintptr_t caller=(uintptr_t)__builtin_return_address(0);
  if(e->freed)report("double-free",e,caller,0);
  check(e,caller);base=e->base;
  if(e->bytes<=QUARANTINE_BYTES){
   while(quarantine_count&&(quarantine_count==QUARANTINE_SLOTS||quarantine_bytes+e->bytes>QUARANTINE_BYTES))evict(caller);
   memset(e->user,0xdd,e->bytes);e->freed=1;e->released=caller;
   quarantine[(quarantine_head+quarantine_count)%QUARANTINE_SLOTS]=(unsigned)(e-entries);
   ++quarantine_count;quarantine_bytes+=e->bytes;unlock();return;
  }
  *e=(struct entry){.user=(void*)1};
 }
 unlock();__real_free(base);
}
void* __wrap_calloc(size_t n,size_t size){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_calloc(n,size);
 if(size&&n>SIZE_MAX/size){errno=ENOMEM;return NULL;}
 size_t bytes=n*size;void*p=cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));if(p)memset(p,0,bytes);return p;
}
void* __wrap_realloc(void*p,size_t bytes){
 if(!p)return cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));
 lock();struct entry*e=find(p);size_t old=0;int owned=e!=NULL;
 if(e){if(e->freed)report("realloc-after-free",e,(uintptr_t)__builtin_return_address(0),0);check(e,(uintptr_t)__builtin_return_address(0));old=e->bytes;}unlock();
 if(!owned)return __real_realloc(p,bytes);
 if(!bytes){__wrap_free(p);return NULL;}
 void*next=cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));if(!next)return NULL;
 memcpy(next,p,old<bytes?old:bytes);__wrap_free(p);return next;
}
size_t __wrap_malloc_usable_size(void*p){
 if(!p)return 0;
 lock();struct entry*e=find(p);size_t bytes=e?e->bytes:0;int owned=e!=NULL;unlock();return owned?bytes:__real_malloc_usable_size(p);
}
