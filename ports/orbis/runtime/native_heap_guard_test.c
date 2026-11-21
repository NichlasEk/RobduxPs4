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
 for(unsigned i=0;i<2000;++i){size_t n=1+i%127;unsigned char*p=cordial_guard_malloc(n,(uintptr_t)arg);assert(p&&!((uintptr_t)p&15));memset(p,71,n);assert(__wrap_malloc_usable_size(p)==n);p=__wrap_realloc(p,n+100);assert(p);for(size_t j=0;j<n;++j)assert(p[j]==71);__wrap_free(p);p=__wrap_calloc(n,3);assert(p);for(size_t j=0;j<n*3;++j)assert(!p[j]);__wrap_free(p);}return 0;
}
int main(void){
 struct rlimit limit={0,0};setrlimit(RLIMIT_CORE,&limit);
 char name[]="/tmp/cordial-heap-guard-XXXXXX";log_fd=mkstemp(name);assert(log_fd>=0);unlink(name);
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
 close(log_fd);puts("PASS native allocation guards: mixed ownership, concurrency, realloc, bounds, overflow");
}
