/* Public endpoints and fixed echo bytes only; never read session data. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <orbis/Net.h>
#ifdef CORDIAL_NETWORK_EMBEDDED
#include "epoll/api.h"
extern int kqueue(void);
extern int cordial_loader_fstat(int,struct stat*);
extern int cordial_epoll_startup_check(void);
extern int cordial_network_guest_poll(int,int,int*,int*);
extern int cordial_network_guest_connect(const void*,int,int*,int*);
extern void cordial_network_guest_wakes(int*,int*,int*,int*);
#endif
#include <orbis/Http.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>
/* The SDK leaves these declarations untyped; use reviewed UT99 ABI layouts. */
struct NetEvent {uint32_t events,pad;uint64_t ident,data;};
extern int net_ep_create(const char*,int) __asm__("sceNetEpollCreate");
extern int net_ep_ctl(int,int,int,struct NetEvent*) __asm__("sceNetEpollControl");
extern int net_ep_wait(int,struct NetEvent*,int,int) __asm__("sceNetEpollWait");
extern int net_ep_destroy(int) __asm__("sceNetEpollDestroy");
extern int* net_errno(void) __asm__("sceNetErrnoLoc");
_Static_assert(sizeof(struct NetEvent)==24,"native epoll event ABI");
extern int http_recv_timeout(int,uint32_t) __asm__("sceHttpSetRecvTimeOut");
static int log_fd;
#define LOG(...) do {char line[512];int n=snprintf(line,sizeof(line),__VA_ARGS__);if(n>0){if(n>510)n=510;line[n++]='\n';write(log_fd,line,n);}} while(0)
static void tcp_test(const char* ip,int port,int native,int echo){
 struct sockaddr_in a={0};a.sin_len=sizeof(a);a.sin_family=AF_INET;a.sin_port=htons(port);
 if(inet_pton(AF_INET,ip,&a.sin_addr)!=1){LOG("FAIL invalid numeric test address");return;}
 errno=0;int fd=native?sceNetSocket("robdux-nettest",2,1,0):socket(AF_INET,SOCK_STREAM,0);
 LOG("TCP path=%s target=%s port=%d socket=%d errno=%d",native?"sceNet":"POSIX",ip,port,fd,native?*net_errno():errno);
 if(fd<0)return;
 int one=1,rc=native?sceNetSetsockopt(fd,0xffff,0x1200,&one,4):fcntl(fd,F_SETFL,O_NONBLOCK);
 LOG("NONBLOCK native=%d rc=%d error=%d",native,rc,native?*net_errno():errno);
 if(rc<0)goto done;
 errno=0;rc=native?sceNetConnect(fd,(OrbisNetSockaddr*)&a,sizeof(a)):connect(fd,(struct sockaddr*)&a,sizeof(a));
 LOG("CONNECT native=%d rc=%d error=%d",native,rc,native?*net_errno():errno);
 int wait=-1,ep=-1;
 if(native){
  ep=net_ep_create("robdux-nettest",0);struct NetEvent ev={.events=2|0x18,.data=1};
  int ctl=ep<0?-1:net_ep_ctl(ep,1,fd,&ev);if(!ctl)wait=net_ep_wait(ep,&ev,1,5000000);
  LOG("READY native=1 ep=%d ctl=%d wait=%d events=%x error=%d",ep,ctl,wait,ev.events,*net_errno());
 }else{struct pollfd p={fd,POLLOUT,0};wait=poll(&p,1,5000);LOG("READY native=0 wait=%d events=%x error=%d",wait,p.revents,errno);}
 int pending=-1;unsigned len=4;rc=native?sceNetGetsockopt(fd,0xffff,0x1007,&pending,&len):getsockopt(fd,SOL_SOCKET,SO_ERROR,&pending,&len);
 LOG("CONNECTED native=%d ready=%d option_rc=%d pending=%d",native,wait,rc,pending);
#ifdef CORDIAL_NETWORK_EMBEDDED
 if(!native && wait>0&&!rc&&!pending){
  int guest_events=0,guest_error=0;int guest_rc=cordial_network_guest_poll(fd,1000,&guest_events,&guest_error);LOG("ANDROID_POLL rc=%d events=%x error=%d",guest_rc,guest_events,guest_error);
  int native_ready=0,android_ready=0,failures=0;
  for(int i=0;i<16;++i){
   struct pollfd zero={fd,POLLOUT,0};int r=poll(&zero,1,0);native_ready+=r>0;failures+=r<0;
   r=cordial_network_guest_poll(fd,0,&guest_events,&guest_error);android_ready+=r>0;failures+=r<0;
  }
  LOG("ZERO_POLL trials=16 native_ready=%d android_ready=%d errors=%d",native_ready,android_ready,failures);
  if(!echo){
   int connect_rc,connect_error;int guest_fd=cordial_network_guest_connect(&a.sin_addr,port,&connect_rc,&connect_error);
   int ge=0,err=0,gr=guest_fd<0?-1:cordial_network_guest_poll(guest_fd,5000,&ge,&err);
   int pending=-1;unsigned length=sizeof(pending);int option_rc=guest_fd<0?-1:getsockopt(guest_fd,SOL_SOCKET,SO_ERROR,&pending,&length);
   LOG("ANDROID_CONNECT fd=%d connect=%d error=%d poll=%d events=%x poll_error=%d option=%d pending=%d",guest_fd,connect_rc,connect_error,gr,ge,err,option_rc,pending);
   if(guest_fd>=0)close(guest_fd);
  }
  int flags=fcntl(fd,F_GETFL),clo=fcntl(fd,F_SETFD,FD_CLOEXEC),readback=fcntl(fd,F_GETFD);
  LOG("FLAGS getfl=%d setclo=%d getclo=%d errno=%d",flags,clo,readback,errno);
  int raw=kqueue();int raw_error=errno;LOG("KQUEUE raw=%d errno=%d init=%d",raw,raw_error,cordial_epoll_startup_check());if(raw>=0){LOG("KQUEUE getfd=%d setfd=%d",fcntl(raw,F_GETFD),fcntl(raw,F_SETFD,FD_CLOEXEC));close(raw);}
  int plain=cordial_shim_epoll_create1(0);LOG("EPOLL plain=%d errno=%d",plain,errno);if(plain>=0)epoll_shim_close(plain);
  struct stat st={0};int st_rc=fstat(fd,&st);LOG("SOCKET fstat=%d mode=%x errno=%d",st_rc,st.st_mode,errno);st_rc=cordial_loader_fstat(fd,&st);LOG("SOCKET loader_fstat=%d mode=%x errno=%d",st_rc,st.st_mode,errno);
  int eq=cordial_shim_epoll_create1(O_CLOEXEC);struct CordialEpollEvent ev={.events=4,.data=0x1234},got={0};
  int ctl=eq<0?-1:cordial_shim_epoll_ctl(eq,1,fd,&ev);int ready=ctl?-1:cordial_shim_epoll_wait(eq,&got,1,1000);
  LOG("GUEST_EPOLL create=%d ctl=%d wait=%d events=%x data=%llx errno=%d",eq,ctl,ready,got.events,(unsigned long long)got.data,errno);
  if(eq>=0)epoll_shim_close(eq);
  int pair[2];if(!pipe(pair)){char b=0;write(pair[1],"x",1);struct pollfd mixed[2]={{fd,POLLOUT,0},{pair[0],POLLIN,0}};
   int r=poll(mixed,2,1000);int read_result=read(pair[0],&b,1);LOG("MIXED_POLL ready=%d socket=%x pipe=%x read=%d match=%d",r,mixed[0].revents,mixed[1].revents,read_result,b=='x');close(pair[0]);close(pair[1]);}
 }
#endif
 if(wait>0&&!rc&&!pending&&echo){
  const char payload[]="ROBDUX-NET-TEST";char buf[sizeof(payload)]={0};
  int sent=native?sceNetSend(fd,payload,sizeof(payload),0):send(fd,payload,sizeof(payload),0);
  int received=0;for(int i=0;i<100 && received<(int)sizeof(payload);++i){
   int n=native?sceNetRecv(fd,buf+received,sizeof(buf)-received,0):recv(fd,buf+received,sizeof(buf)-received,0);
   if(n>0)received+=n;else if(n==0)break;usleep(50000);
  }
  LOG("ECHO native=%d sent=%d received=%d matched=%d",native,sent,received,received==(int)sizeof(payload)&&!memcmp(buf,payload,sizeof(payload)));
 }
 if(ep>=0)net_ep_destroy(ep);
 done:if(native)sceNetSocketClose(fd);else close(fd);
}
int cordial_network_compare(void){
 log_fd=open("/data/cordial-network-compare-native-v8.log",O_WRONLY|O_CREAT|O_TRUNC,0644);if(log_fd<0)return 1;
 LOG("BEGIN network comparison native-v8; no authentication or TLS verification bypass");
 int m=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);LOG("MODULE net=%x",m);
 int init=sceNetInit();LOG("NET init=%x",init);
 if(init<0){LOG("END network init failed");close(log_fd);return 1;}
#ifdef CORDIAL_NETWORK_EMBEDDED
 int pair_error,pair_ready,event_error,event_ready;
 cordial_network_guest_wakes(&pair_error,&pair_ready,&event_error,&event_ready);
 LOG("ANDROID_WAKE pair_error=%d pair_ready=%d event_error=%d event_ready=%d",pair_error,pair_ready,event_error,event_ready);
#endif
 char config_data[192]={0};int config=open("/app0/network-targets.txt",O_RDONLY);
 if(config<0){LOG("END missing test configuration errno=%d",errno);return 1;}int count=read(config,config_data,sizeof(config_data)-1);close(config);if(count<=0)return 1;
 char* lan=strtok(config_data," \n");char* port_text=strtok(NULL," \n");char* wan=strtok(NULL," \n");if(!lan||!port_text||!wan)return 1;int port=atoi(port_text);
 tcp_test(lan,port,0,1);tcp_test(lan,port,1,1);
 tcp_test(wan,443,0,0);tcp_test(wan,443,1,0);
 OrbisNetDnsInfo dns={0};int dc=sceNetGetDnsInfo(&dns,0);LOG("DNS config result=%d primary_present=%d secondary_present=%d",dc,!!dns.primary_dns,!!dns.secondary_dns);
 const char* host="auth.roblox.com";struct addrinfo hints={0},*answer=NULL;hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
 LOG("DNS POSIX begin");errno=0;int gai=getaddrinfo(host,"443",&hints,&answer);LOG("DNS POSIX rc=%d errno=%d result=%d",gai,errno,answer!=NULL);if(answer)freeaddrinfo(answer);
 int pool=sceNetPoolCreate("robdux-nettest",64*1024,0);LOG("NET pool=%d",pool);
 int rid=pool<0?-1:sceNetResolverCreate("robdux-dns",pool,0);LOG("DNS native resolver=%d",rid);
 if(rid>=0){OrbisNetInAddr addr={0};LOG("DNS native begin");int r=sceNetResolverStartNtoa(rid,host,&addr,3000000,1,0);LOG("DNS native rc=%d errno=%d address_present=%d",r,*net_errno(),!!addr.s_addr);sceNetResolverDestroy(rid);}
 LOG("MODULE ssl=%x",sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL));
 LOG("MODULE http=%x",sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP));
 int ssl=sceSslInit(1024*1024);LOG("SSL init=%d",ssl);
 int http=ssl<0||pool<0?-1:sceHttpInit(pool,ssl,1024*1024);LOG("HTTP init=%d",http);
 if(http>=0){
  int tpl=sceHttpCreateTemplate(http,"Robdux-Network-Probe/1",ORBIS_HTTP_VERSION_1_1,0);LOG("HTTP template=%d",tpl);
  if(tpl>=0){
   sceHttpSetConnectTimeOut(tpl,5000000);sceHttpSetResolveTimeOut(tpl,5000000);sceHttpSetSendTimeOut(tpl,5000000);http_recv_timeout(tpl,5000000);
   int con=sceHttpCreateConnectionWithURL(tpl,"https://auth.roblox.com/",false);LOG("HTTPS connection=%d",con);
   if(con>=0){int req=sceHttpCreateRequestWithURL(con,ORBIS_METHOD_HEAD,"https://auth.roblox.com/",0);LOG("HTTPS request=%d",req);
    if(req>=0){LOG("HTTPS send begin");int r=sceHttpSendRequest(req,NULL,0),status=0;int sr=r<0?-1:sceHttpGetStatusCode(req,&status);LOG("HTTPS send_rc=%x status_rc=%d status=%d",r,sr,status);sceHttpDeleteRequest(req);}sceHttpDeleteConnection(con);
   }sceHttpDeleteTemplate(tpl);
  }sceHttpTerm(http);
 }
 if(ssl>=0)sceSslTerm(ssl);if(pool>=0)sceNetPoolDestroy(pool);
 LOG("END network comparison native-v8");close(log_fd);return 0;
}

#ifndef CORDIAL_NETWORK_EMBEDDED
int main(void){return cordial_network_compare();}
#endif
