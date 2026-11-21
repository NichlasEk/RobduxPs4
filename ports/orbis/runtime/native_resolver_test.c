#include <stddef.h>
#include <orbis/Net.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>
static int requests,timeout_mode,pools,resolvers;
int* mock_errno(void) __asm__("sceNetErrnoLoc");
int* mock_errno(void){static int e=ETIMEDOUT;return &e;}
int sceNetPoolCreate(const char* name,int size,int flags){(void)name;(void)flags;assert(size>=16384);++pools;return 1;}
void sceNetPoolDestroy(int p){assert(p==1);--pools;}
int sceNetResolverCreate(const char* name,int p,int flags){(void)name;(void)flags;assert(p==1);++resolvers;return 2;}
int sceNetResolverDestroy(int r){assert(r==2);--resolvers;return 0;}
int sceNetResolverStartNtoa(int r,const char* name,OrbisNetInAddr* addr,int us,int retry,int flags){assert(r==2&&us==3000000&&retry==1&&!flags);assert(!strcmp(name,"public.example"));++requests;if(timeout_mode)return -42;unsigned char ip[4]={127,9,8,7};memcpy(addr,ip,4);return 0;}
extern int __real_getaddrinfo(const char*,const char*,const struct addrinfo*,struct addrinfo**);
extern void* __real_malloc(size_t),*__real_calloc(size_t,size_t);extern void __real_free(void*);extern char* __real_strdup(const char*);
static int tracking,budget,live;static void* allocations[128];
static int fail(void){if(tracking&&budget--==0){errno=ENOMEM;return 1;}return 0;}
static void* remember(void* p){if(tracking&&p){assert(live<128);allocations[live++]=p;}return p;}
void* __wrap_malloc(size_t n){return fail()?NULL:remember(__real_malloc(n));}
void* __wrap_calloc(size_t n,size_t s){return fail()?NULL:remember(__real_calloc(n,s));}
char* __wrap_strdup(const char* s){return fail()?NULL:remember(__real_strdup(s));}
void __wrap_free(void* p){for(int i=0;i<live;++i)if(allocations[i]==p){allocations[i]=allocations[--live];break;}__real_free(p);}
int main(void){
 struct addrinfo h={.ai_family=AF_INET,.ai_socktype=SOCK_STREAM,.ai_flags=AI_CANONNAME},*p=NULL;
 assert(!getaddrinfo("public.example","443",&h,&p));assert(p&&p->ai_family==AF_INET&&p->ai_socktype==SOCK_STREAM&&!strcmp(p->ai_canonname,"public.example"));assert(ntohs(((struct sockaddr_in*)p->ai_addr)->sin_port)==443);assert(!pools&&!resolvers);freeaddrinfo(p);
 int before=requests;h.ai_flags=AI_NUMERICHOST;assert(getaddrinfo("public.example","443",&h,&p)==EAI_NONAME&&!p&&requests==before);
 assert(!getaddrinfo("127.0.0.1","80",&h,&p)&&requests==before);freeaddrinfo(p);
 /* A list allocated outside our wrapper must retain original libc ownership. */
 assert(!__real_getaddrinfo("127.0.0.1","80",&h,&p));freeaddrinfo(p);
 h.ai_flags=AI_CANONNAME;h.ai_socktype=0;assert(!getaddrinfo("public.example","443",&h,&p)&&p&&p->ai_next);freeaddrinfo(p->ai_next);assert(!p->ai_next);freeaddrinfo(p);h.ai_socktype=SOCK_STREAM;
 int succeeded=0,failures=0;
 for(int i=0;i<20&&!succeeded;++i){tracking=1;budget=i;int rc=getaddrinfo("public.example","443",&h,&p);if(!rc){assert(p);freeaddrinfo(p);succeeded=1;}else{assert(rc==EAI_MEMORY&&!p);++failures;}assert(!live&&!pools&&!resolvers);tracking=0;}
 assert(succeeded&&failures>=4);
 struct hostent host,*result=NULL;int error=0;char small[2],buffer[1024];
 assert(gethostbyname_r("public.example",&host,small,sizeof(small),&result,&error)==ERANGE&&!result&&error==-1);
 assert(!gethostbyname_r("public.example",&host,buffer,sizeof(buffer),&result,&error)&&result==&host&&!error);assert(host.h_length==4&&host.h_addr_list[0]&&!host.h_addr_list[1]&&!strcmp(host.h_name,"public.example"));
 timeout_mode=1;assert(getaddrinfo("public.example","443",&h,&p)==EAI_AGAIN&&!p&&!pools&&!resolvers);
 puts("PASS native DNS numeric bypass/canonical names/ownership/allocation cleanup/hostent bounds/timeout");
}
