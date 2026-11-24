#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <malloc.h>
#include <pthread.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/mman.h>
static int log_fd;
static int test_open(const char*p,int flags,...){(void)flags;return strstr(p,"client-native-heap-guard")?dup(log_fd):log_fd;}
#define open test_open
#define __real_memalign memalign
#define __real_posix_memalign posix_memalign
int __malloc_replaced;
#define __real_malloc malloc
#define __real_calloc calloc
#define __real_realloc realloc
#define __real_free free
#define __real_malloc_usable_size malloc_usable_size
#include "native_heap_guard.c"
#undef open
static void* stress(void*arg){
 for(unsigned i=0;i<2000;++i){size_t n=1+i%127;unsigned char*p=cordial_guard_malloc(n,(uintptr_t)arg);assert(p&&!((uintptr_t)p&15));memset(p,71,n);assert(__wrap_malloc_usable_size(p)>=n);p=__wrap_realloc(p,n+100);assert(p);for(size_t j=0;j<n;++j)assert(p[j]==71);__wrap_free(p);p=__wrap_calloc(n,3);assert(p);for(size_t j=0;j<n*3;++j)assert(!p[j]);__wrap_free(p);}return 0;
}
int main(void){
 FILE* profile=tmpfile();assert(profile);cordial_menu_profile_start(profile);
 struct rlimit limit={0,0};setrlimit(RLIMIT_CORE,&limit);
 // Every corruption position, short tails and unaligned starts must report
 // the first changed byte. An inaccessible following page catches overreads.
 long pagesize=sysconf(_SC_PAGESIZE);assert(pagesize>0);
 unsigned char*pages=mmap(NULL,(size_t)pagesize*2,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
 assert(pages!=MAP_FAILED);assert(!mprotect(pages+pagesize,(size_t)pagesize,PROT_NONE));
 const unsigned char fills[]={0xa7,0x5d,0xdd};
 for(unsigned f=0;f<sizeof(fills);++f)for(size_t n=0;n<=97;++n){
  unsigned char*p=pages+pagesize-n;memset(p,fills[f],n);
  assert(changed_byte(p,n,fills[f])==n);
  for(size_t at=0;at<n;++at){p[at]^=1;assert(changed_byte(p,n,fills[f])==at);p[at]^=1;}
  if(n>1){p[0]^=1;p[n-1]^=1;assert(changed_byte(p,n,fills[f])==0);}
 }
 assert(!munmap(pages,(size_t)pagesize*2));
 char name[]="/tmp/cordial-heap-guard-XXXXXX";log_fd=mkstemp(name);assert(log_fd>=0);unlink(name);
 // Disabled diagnostics must bypass the guard lock and registry entirely.
 busy=1;
 void* plain=cordial_guard_malloc(64,0);assert(plain);
 plain=__wrap_realloc(plain,128);assert(plain);
 assert(__wrap_malloc_usable_size(plain)>=128);
 __wrap_free(plain);busy=0;
 pthread_t plain_threads[4];
 for(unsigned i=0;i<4;++i)assert(!pthread_create(&plain_threads[i],0,stress,(void*)(uintptr_t)i));
 for(unsigned i=0;i<4;++i)assert(!pthread_join(plain_threads[i],0));
 cordial_allocator_serialization(1);
 for(unsigned i=0;i<4;++i)assert(!pthread_create(&plain_threads[i],0,stress,(void*)(uintptr_t)i));
 for(unsigned i=0;i<4;++i)assert(!pthread_join(plain_threads[i],0));
 cordial_allocator_lock();
 plain=cordial_guard_malloc(37,0);assert(plain);__wrap_free(plain);
 cordial_allocator_unlock();
 cordial_allocator_serialization(0);
 void*old=cordial_guard_malloc(64,0);assert(old);cordial_native_heap_guard_enable();__wrap_free(old);
 for(size_t align=16;align<=16384;align*=2){void*p=NULL;errno=77;assert(!__wrap_posix_memalign(&p,align,73)&&errno==77);assert(!((uintptr_t)p&(align-1)));memset(p,9,73);__wrap_free(p);p=__wrap_aligned_alloc(align,align*2);assert(p&&!((uintptr_t)p&(align-1)));__wrap_free(p);}
 pthread_t threads[4];for(unsigned i=0;i<4;++i)assert(!pthread_create(&threads[i],0,stress,(void*)(uintptr_t)i));for(unsigned i=0;i<4;++i)assert(!pthread_join(threads[i],0));
 errno=0;assert(!__wrap_calloc(SIZE_MAX,2)&&errno==ENOMEM);assert(!cordial_guard_malloc(SIZE_MAX,0));
 for(int side=0;side<2;++side){pid_t child=fork();assert(child>=0);if(!child){unsigned char*p=cordial_guard_malloc(17,123);p[side?17:-1]=0;__wrap_free(p);_exit(1);}int status;assert(waitpid(child,&status,0)==child);assert(WIFSIGNALED(status)&&WTERMSIG(status)==SIGABRT);}
 for(int kind=0;kind<3;++kind){
  pid_t child=fork();assert(child>=0);
  if(!child){
   unsigned char*p=cordial_guard_malloc(37,456);__wrap_free(p);
   if(kind==0)__wrap_free(p);
   if(kind==1)(void)__wrap_realloc(p,71);
   if(kind==2){p[19]=0;for(unsigned i=0;i<QUARANTINE_SLOTS+1;++i)__wrap_free(cordial_guard_malloc(37,789));}
   _exit(1);
  }
  int status;assert(waitpid(child,&status,0)==child);assert(WIFSIGNALED(status)&&WTERMSIG(status)==SIGABRT);
 }
 assert(quarantine_count<=QUARANTINE_SLOTS&&quarantine_bytes<=QUARANTINE_BYTES);
 cordial_menu_profile_report(0,0);fclose(profile);close(log_fd);puts("PASS native allocation guards: mixed ownership, concurrency, realloc, bounds, overflow");
}
