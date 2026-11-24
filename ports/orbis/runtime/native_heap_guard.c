// Opt-in native allocation boundary diagnostic. Guest heap ownership is unchanged.
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include "menu_profile.h"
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
/* Scan every byte, but do the common unchanged case a word at a time. memcpy
 * permits unaligned user sizes without aliasing or reads beyond the region. */
static size_t changed_byte(const unsigned char*p,size_t bytes,unsigned char fill){
 const uint64_t expected=UINT64_C(0x0101010101010101)*fill;
 size_t i=0;
 for(;bytes-i>=sizeof(uint64_t);i+=sizeof(uint64_t)){
  uint64_t word;memcpy(&word,p+i,sizeof(word));
  if(word!=expected){
   for(size_t j=0;j<sizeof(word);++j)if(p[i+j]!=fill)return i+j;
  }
 }
 for(;i<bytes;++i)if(p[i]!=fill)return i;
 return bytes;
}
static void evict(uintptr_t caller){
 struct entry*e=&entries[quarantine[quarantine_head]];
 check(e,caller);
 unsigned char*p=e->user;
 size_t changed=changed_byte(p,e->bytes,0xdd);
 if(changed!=e->bytes)report("write-after-free",e,caller,(long)changed);
 void*base=e->base;quarantine_bytes-=e->bytes;
 *e=(struct entry){.user=(void*)1};
 quarantine_head=(quarantine_head+1)%QUARANTINE_SLOTS;--quarantine_count;
 // The pinned real free cannot call our wrapped malloc/free; its backing
 // registry has a separate lock. Never expose the guarded user pointer.
 __real_free(base);
}
static void check(struct entry*e,uintptr_t caller){
 unsigned char*user=e->user,*base=user-PAD;
 size_t prefix=changed_byte(base,PAD,0xa7),suffix=changed_byte(user+e->bytes,PAD,0x5d);
 if(prefix<PAD && prefix<=suffix)report("prefix",e,caller,(long)prefix-PAD);
 if(suffix<PAD)report("suffix",e,caller,(long)(e->bytes+suffix));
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
void* cordial_guard_malloc(size_t bytes,uintptr_t caller);
void __wrap_free(void*p);
void* __wrap_memalign(size_t alignment,size_t bytes);
static void* guard_malloc_impl(size_t bytes,uintptr_t caller){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_malloc(bytes);
 return aligned(16,bytes,caller);
}
static void* guard_memalign_impl(size_t alignment,size_t bytes){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_memalign(alignment,bytes);
 return aligned(alignment,bytes,(uintptr_t)__builtin_return_address(0));
}
static void* guard_internal_memalign_impl(size_t alignment,size_t bytes){return __wrap_memalign(alignment,bytes);}
static int guard_posix_memalign_impl(void**out,size_t alignment,size_t bytes){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_posix_memalign(out,alignment,bytes);
 if(!out||alignment<sizeof(void*)||(alignment&(alignment-1)))return EINVAL;
 int saved=errno;void*p=aligned(alignment,bytes,(uintptr_t)__builtin_return_address(0));int error=p?0:errno;errno=saved;if(p)*out=p;return error;
}
static void* guard_aligned_alloc_impl(size_t alignment,size_t bytes){
 if(!alignment||(alignment&(alignment-1))||bytes%alignment){errno=EINVAL;return NULL;}
 return __wrap_memalign(alignment,bytes);
}
static void guard_free_impl(void*p){
 if(!p)return;
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE)){__real_free(p);return;}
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
static void* guard_calloc_impl(size_t n,size_t size){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_calloc(n,size);
 if(size&&n>SIZE_MAX/size){errno=ENOMEM;return NULL;}
 size_t bytes=n*size;void*p=cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));if(p)memset(p,0,bytes);return p;
}
static void* guard_realloc_impl(void*p,size_t bytes){
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_realloc(p,bytes);
 if(!p)return cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));
 lock();struct entry*e=find(p);size_t old=0;int owned=e!=NULL;
 if(e){if(e->freed)report("realloc-after-free",e,(uintptr_t)__builtin_return_address(0),0);check(e,(uintptr_t)__builtin_return_address(0));old=e->bytes;}unlock();
 if(!owned)return __real_realloc(p,bytes);
 if(!bytes){__wrap_free(p);return NULL;}
 void*next=cordial_guard_malloc(bytes,(uintptr_t)__builtin_return_address(0));if(!next)return NULL;
 memcpy(next,p,old<bytes?old:bytes);__wrap_free(p);return next;
}
static size_t guard_usable_size_impl(void*p){
 if(!p)return 0;
 if(!__atomic_load_n(&enabled,__ATOMIC_ACQUIRE))return __real_malloc_usable_size(p);
 lock();struct entry*e=find(p);size_t bytes=e?e->bytes:0;int owned=e!=NULL;unlock();return owned?bytes:__real_malloc_usable_size(p);
}

// Serialize native allocator entry points independently of heap diagnostics.
// Initialization can allocate, so the gate opens only after mutex creation.
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#include <pthread.h>
static OrbisPthreadMutex allocator_mutex;
#else
#include <pthread.h>
static pthread_mutex_t allocator_mutex;
#endif
static int allocator_ready;
static unsigned allocator_serialized;
__attribute__((constructor)) static void allocator_init(void) {
#ifdef CORDIAL_ORBIS
 OrbisPthreadMutexattr attr;
 if(scePthreadMutexattrInit(&attr) ||
    scePthreadMutexattrSettype(&attr,PTHREAD_MUTEX_RECURSIVE) ||
    scePthreadMutexInit(&allocator_mutex,&attr,"cordial-allocator"))abort();
 if(scePthreadMutexattrDestroy(&attr))abort();
#else
 pthread_mutexattr_t attr;
 if(pthread_mutexattr_init(&attr) ||
    pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE) ||
    pthread_mutex_init(&allocator_mutex,&attr))abort();
 if(pthread_mutexattr_destroy(&attr))abort();
#endif
 allocator_ready=1;
}
static _Thread_local unsigned allocator_profile_depth;
static _Thread_local uint64_t allocator_profile_start,allocator_profile_acquired;
void cordial_allocator_lock(void) {
 if(!allocator_ready)return;
 if(allocator_profile_depth++==0)allocator_profile_start=cordial_menu_profile_allocator_begin();
#ifdef CORDIAL_ORBIS
 if(scePthreadMutexLock(&allocator_mutex))abort();
#else
 if(pthread_mutex_lock(&allocator_mutex))abort();
#endif
 if(allocator_profile_depth==1&&allocator_profile_start)allocator_profile_acquired=cordial_menu_profile_clock();
}
void cordial_allocator_unlock(void) {
 if(!allocator_ready)return;
 if(--allocator_profile_depth==0&&allocator_profile_start){
  cordial_menu_profile_allocator_end(allocator_profile_start,allocator_profile_acquired);
  allocator_profile_start=0;
 }
#ifdef CORDIAL_ORBIS
 if(scePthreadMutexUnlock(&allocator_mutex))abort();
#else
 if(pthread_mutex_unlock(&allocator_mutex))abort();
#endif
}
void cordial_allocator_serialization(int enabled) {
 cordial_allocator_lock();
 __atomic_store_n(&allocator_serialized,!!enabled,__ATOMIC_RELEASE);
 cordial_allocator_unlock();
}
static int allocator_enter(void) {
 if(!__atomic_load_n(&allocator_serialized,__ATOMIC_ACQUIRE))return 0;
 cordial_allocator_lock();
 if(__atomic_load_n(&allocator_serialized,__ATOMIC_ACQUIRE))return 1;
 cordial_allocator_unlock();
 return 0;
}
static void allocator_leave(int locked) {
 if(locked)cordial_allocator_unlock();
}

void* cordial_guard_malloc(size_t bytes,uintptr_t caller) {
 int locked=allocator_enter();
 void* result=guard_malloc_impl(bytes,caller);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

void* __wrap_memalign(size_t alignment,size_t bytes) {
 int locked=allocator_enter();
 void* result=guard_memalign_impl(alignment,bytes);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

void* __wrap___memalign(size_t alignment,size_t bytes) {
 int locked=allocator_enter();
 void* result=guard_internal_memalign_impl(alignment,bytes);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

int __wrap_posix_memalign(void**out,size_t alignment,size_t bytes) {
 int locked=allocator_enter();
 int result=guard_posix_memalign_impl(out,alignment,bytes);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

void* __wrap_aligned_alloc(size_t alignment,size_t bytes) {
 int locked=allocator_enter();
 void* result=guard_aligned_alloc_impl(alignment,bytes);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

void __wrap_free(void*p) {
 int locked=allocator_enter();
 guard_free_impl(p);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
}

void* __wrap_calloc(size_t n,size_t size) {
 int locked=allocator_enter();
 void* result=guard_calloc_impl(n,size);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

void* __wrap_realloc(void*p,size_t bytes) {
 int locked=allocator_enter();
 void* result=guard_realloc_impl(p,bytes);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}

size_t __wrap_malloc_usable_size(void*p) {
 int locked=allocator_enter();
 size_t result=guard_usable_size_impl(p);
 int saved_errno=errno;
 allocator_leave(locked);
 errno=saved_errno;
 return result;
}
