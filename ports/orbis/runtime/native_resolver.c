/* Preserve libc addrinfo ownership while resolving names via sceNet on PS4.
 * Numeric address/service parsing remains with the SDK. Native name lookup is
 * IPv4, matching the verified console path; it never invents IPv6 answers. */
#include <stddef.h>
#include <stdint.h>
#include <orbis/Net.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdatomic.h>
#include "native_network_trace.h"
extern int __real_getaddrinfo(const char*,const char*,const struct addrinfo*,struct addrinfo**);
extern void __real_freeaddrinfo(struct addrinfo*);
extern int* resolver_errno(void) __asm__("sceNetErrnoLoc");
struct Owned {struct Owned* next;struct addrinfo* head;};
static struct Owned* owned;
static atomic_flag ownership=ATOMIC_FLAG_INIT;
static void lock(void){while(atomic_flag_test_and_set_explicit(&ownership,memory_order_acquire)){};}
static void unlock(void){atomic_flag_clear_explicit(&ownership,memory_order_release);}
static void free_nodes(struct addrinfo* p){while(p){struct addrinfo* n=p->ai_next;free(p->ai_addr);free(p->ai_canonname);free(p);p=n;}}
void __wrap_freeaddrinfo(struct addrinfo* p){
 if(!p)return;lock();struct Owned** at=&owned;struct Owned* empty=NULL;int found=0;
 while(*at){
  struct addrinfo** node=&(*at)->head;while(*node&&*node!=p)node=&(*node)->ai_next;
  if(*node){*node=NULL;found=1;if(!(*at)->head){empty=*at;*at=empty->next;}break;}
  at=&(*at)->next;
 }
 unlock();if(found){free_nodes(p);free(empty);}else __real_freeaddrinfo(p);
}
static int native_name(const char* name,struct in_addr* address){
 size_t length=strlen(name);if(!length||length>253)return EAI_NONAME;
 int pool=sceNetPoolCreate("cordial-dns",16*1024,0);
 if(pool<0){errno=*resolver_errno();return EAI_SYSTEM;}
 int resolver=sceNetResolverCreate("cordial-dns",pool,0);
 if(resolver<0){int e=*resolver_errno();sceNetPoolDestroy(pool);errno=e;return EAI_SYSTEM;}
 OrbisNetInAddr result={0};int rc=sceNetResolverStartNtoa(resolver,name,&result,3000000,1,0);int e=*resolver_errno();
 sceNetResolverDestroy(resolver);sceNetPoolDestroy(pool);NET_NOTE("dns",rc,rc<0?e:0);
 if(rc<0)return e==EINVAL?EAI_NONAME:EAI_AGAIN;
 memcpy(address,&result,4);return 0;
}
static int lookup(const char* node,const char* service,const struct addrinfo* hints,struct addrinfo** out){
 if(!out)return EAI_FAIL;*out=NULL;
 struct addrinfo numeric={0};if(hints)numeric=*hints;
 /* Let libc reject invalid hints and resolve numeric/NULL nodes first. */
 numeric.ai_flags|=AI_NUMERICHOST;struct addrinfo* result=NULL;
 int rc=__real_getaddrinfo(node,service,&numeric,&result);NET_NOTE("dns_numeric",rc,rc==EAI_SYSTEM?errno:0);int named=0;
 if(rc==EAI_NONAME&&node&&!(hints&& (hints->ai_flags&AI_NUMERICHOST))){
  if(numeric.ai_family!=AF_UNSPEC&&numeric.ai_family!=AF_INET)return EAI_NONAME;
  struct in_addr address;rc=native_name(node,&address);if(rc)return rc;
  char ip[INET_ADDRSTRLEN];if(!inet_ntop(AF_INET,&address,ip,sizeof(ip)))return EAI_SYSTEM;
  numeric.ai_family=AF_INET;rc=__real_getaddrinfo(ip,service,&numeric,&result);named=1;
 }
 if(rc)return rc;
 struct Owned* entry=calloc(1,sizeof(*entry));if(!entry){__real_freeaddrinfo(result);return EAI_MEMORY;}
 struct addrinfo** tail=&entry->head;
 for(struct addrinfo* src=result;src;src=src->ai_next){
  struct addrinfo* dst=calloc(1,sizeof(*dst));if(!dst)goto nomem;*dst=*src;dst->ai_flags=hints?hints->ai_flags:0;dst->ai_next=NULL;dst->ai_addr=NULL;dst->ai_canonname=NULL;*tail=dst;tail=&dst->ai_next;
  if(src->ai_addrlen){dst->ai_addr=malloc(src->ai_addrlen);if(!dst->ai_addr)goto nomem;memcpy(dst->ai_addr,src->ai_addr,src->ai_addrlen);}
  if(src->ai_canonname){dst->ai_canonname=strdup(named?node:src->ai_canonname);if(!dst->ai_canonname)goto nomem;}
 }
 __real_freeaddrinfo(result);lock();entry->next=owned;owned=entry;unlock();*out=entry->head;return 0;
 nomem:__real_freeaddrinfo(result);free_nodes(entry->head);free(entry);return EAI_MEMORY;
}
int __wrap_getaddrinfo(const char* node,const char* service,const struct addrinfo* hints,struct addrinfo** out){
 NET_NOTE("dns_enter",hints?hints->ai_flags:0,0);
 int rc=lookup(node,service,hints,out);NET_NOTE("dns_result",rc,rc==EAI_SYSTEM?errno:0);return rc;
}
int __wrap_gethostbyname_r(const char* name,struct hostent* host,char* buffer,size_t size,struct hostent** out,int* error){
 if(!out||!error||!host||!buffer||!name)return EINVAL;*out=NULL;
 struct addrinfo hints={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM,.ai_flags=AI_CANONNAME},*answer=NULL;
 int rc=__wrap_getaddrinfo(name,NULL,&hints,&answer);
 if(rc){if(rc==EAI_SYSTEM||rc==EAI_MEMORY){*error=-1;return rc==EAI_MEMORY?ENOMEM:errno;}*error=rc==EAI_AGAIN?TRY_AGAIN:rc==EAI_NONAME?HOST_NOT_FOUND:NO_RECOVERY;return 0;}
 size_t count=0;for(struct addrinfo* p=answer;p;p=p->ai_next)++count;
 size_t alignment=((uintptr_t)buffer+sizeof(void*)-1)&~(uintptr_t)(sizeof(void*)-1);
 size_t pad=alignment-(uintptr_t)buffer,name_size=strlen(name)+1;
 if(count>(SIZE_MAX-name_size-pad)/ (sizeof(char*)+4)-2){__wrap_freeaddrinfo(answer);*error=(-1);return ERANGE;}
 size_t need=pad+(count+2)*sizeof(char*)+count*4+name_size;
 if(size<need){__wrap_freeaddrinfo(answer);*error=(-1);return ERANGE;}
 char** aliases=(char**)alignment;char** addresses=aliases+1;char* values=(char*)(addresses+count+1);aliases[0]=NULL;
 size_t i=0;for(struct addrinfo* p=answer;p;p=p->ai_next){addresses[i]=values+i*4;memcpy(addresses[i],&((struct sockaddr_in*)p->ai_addr)->sin_addr,4);++i;}
 addresses[count]=NULL;char* canonical=values+count*4;memcpy(canonical,name,name_size);
 *host=(struct hostent){.h_name=canonical,.h_aliases=aliases,.h_addrtype=AF_INET,.h_length=4,.h_addr_list=addresses};
 __wrap_freeaddrinfo(answer);*out=host;*error=0;return 0;
}
