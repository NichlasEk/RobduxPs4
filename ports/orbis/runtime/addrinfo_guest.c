#include <netdb.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
int cordial_addrinfo_configured_families;
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static int numeric(int family,const char* name,int type,struct addrinfo** result){
    struct addrinfo hints={0};hints.ai_family=family;hints.ai_socktype=type;
    hints.ai_flags=AI_NUMERICHOST|AI_NUMERICSERV|AI_CANONNAME|AI_ADDRCONFIG;
    return getaddrinfo(name,"4567",&hints,result);
}
static int check_address(struct addrinfo* a,int family,int type){
    CHECK(a&&a->ai_family==family&&a->ai_socktype==type&&a->ai_protocol==(type==SOCK_STREAM?IPPROTO_TCP:IPPROTO_UDP));
    CHECK(a->ai_addr&&a->ai_addrlen==(family==AF_INET?16:28)&&a->ai_addr->sa_family==family);
    const unsigned char* b=(const unsigned char*)a->ai_addr;
    CHECK(b[2]==0x11&&b[3]==0xd7);
    if(family==AF_INET){const unsigned char ip[]={127,2,3,4};CHECK(!memcmp(b+4,ip,4));}
    else{const unsigned char ip[]={0x20,1,0xd,0xb8,0,0,0,0,0,0,0,0,0,0,0x12,0x34};CHECK(!memcmp(b+8,ip,16));}
    return 0;
}
static int names(struct addrinfo* a,const char* expected){
    unsigned char h[66],s[34];memset(h,0xa5,sizeof(h));memset(s,0xa5,sizeof(s));errno=77;
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,64,(char*)s+1,32,NI_NUMERICHOST|NI_NUMERICSERV)&&errno==77);
    CHECK(!strcmp((char*)h+1,expected)&&!strcmp((char*)s+1,"4567"));
    CHECK(h[0]==0xa5&&h[strlen(expected)+2]==0xa5&&h[65]==0xa5&&s[0]==0xa5&&s[6]==0xa5&&s[33]==0xa5);
    memset(h,0xa5,sizeof(h));memset(s,0xa5,sizeof(s));
    CHECK(getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,2,(char*)s+1,32,NI_NUMERICHOST|NI_NUMERICSERV)==(a->ai_family==AF_INET6?EAI_OVERFLOW:EAI_MEMORY));
    CHECK(h[1]==0xa5&&!strcmp((char*)s+1,"4567"));
    memset(s,0xa5,sizeof(s));CHECK(getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,64,(char*)s+1,2,NI_NUMERICHOST|NI_NUMERICSERV)==EAI_MEMORY);
    CHECK(h[1]==0xa5&&s[1]==0xa5);
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,0,(char*)s+1,32,NI_NUMERICHOST|NI_NUMERICSERV)&&h[1]==0xa5);
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,((size_t)1<<32),0,0,NI_NUMERICHOST)&&!strcmp((char*)h+1,expected));
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,0,0,(char*)s+1,((size_t)1<<32),NI_NUMERICSERV)&&!strcmp((char*)s+1,"4567"));
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,0,100,0,100,0));
    CHECK(getnameinfo(a->ai_addr,a->ai_addrlen,0,0,(char*)s+1,32,0x10000)==EAI_BADFLAGS);
    CHECK(getnameinfo(a->ai_addr,a->ai_addrlen,(char*)h+1,64,(char*)s+1,32,NI_NUMERICHOST|NI_NUMERICSERV|NI_NAMEREQD)==EAI_NONAME);
    CHECK(getnameinfo(a->ai_addr,a->ai_addrlen-1,(char*)h+1,64,0,0,NI_NUMERICHOST)==EAI_FAMILY);
    return 0;
}
static void* worker(void* value){
    for(int i=0;i<32;++i){int family=((intptr_t)value+i)&1?AF_INET:AF_INET6;struct addrinfo* a=0;
        if(numeric(family,family==AF_INET?"127.2.3.4":"2001:db8::1234",SOCK_DGRAM,&a))return (void*)1;
        int rc=check_address(a,family,SOCK_DGRAM);freeaddrinfo(a);if(rc)return (void*)(intptr_t)rc;
    }return 0;
}
int cordial_addrinfo_test(void){
    _Static_assert(sizeof(struct addrinfo)==48&&offsetof(struct addrinfo,ai_canonname)==24&&offsetof(struct addrinfo,ai_addr)==32&&offsetof(struct addrinfo,ai_next)==40,"NDK addrinfo ABI");
    struct addrinfo *a=0,*b=0;errno=77;h_errno=88;
    CHECK(!numeric(AF_INET,"127.2.3.4",SOCK_STREAM,&a)&&errno==77&&h_errno==88);
    int rc=check_address(a,AF_INET,SOCK_STREAM);if(rc)return rc;
    CHECK(a->ai_canonname&&!strcmp(a->ai_canonname,"127.2.3.4"));rc=names(a,"127.2.3.4");if(rc)return rc;
    CHECK(!numeric(AF_INET6,"2001:db8::1234",SOCK_DGRAM,&b));rc=check_address(b,AF_INET6,SOCK_DGRAM);if(rc)return rc;
    rc=names(b,"2001:db8::1234");if(rc)return rc;
    freeaddrinfo(b);CHECK(!strcmp(a->ai_canonname,"127.2.3.4"));freeaddrinfo(a);errno=77;freeaddrinfo(0);CHECK(errno==77);
    CHECK(!getaddrinfo("127.2.3.4","4567",0,&a));int stream=0,datagram=0,count=0;
    for(b=a;b;b=b->ai_next){CHECK(++count<=4);CHECK(b->ai_socktype==SOCK_STREAM||b->ai_socktype==SOCK_DGRAM);rc=check_address(b,AF_INET,b->ai_socktype);if(rc)return rc;stream+=b->ai_socktype==SOCK_STREAM;datagram+=b->ai_socktype==SOCK_DGRAM;}
    CHECK(stream==1&&datagram==1);freeaddrinfo(a);
    struct addrinfo hints={0};hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;hints.ai_flags=AI_PASSIVE|AI_NUMERICSERV;
    CHECK(!getaddrinfo(0,"4567",&hints,&a));const unsigned char zero[4]={0};CHECK(!memcmp((char*)a->ai_addr+4,zero,4));freeaddrinfo(a);
    hints.ai_flags=AI_NUMERICHOST|AI_NUMERICSERV;a=(void*)1;CHECK(getaddrinfo("invalid.invalid","4567",&hints,&a)==EAI_NONAME&&!a);
    CHECK(getaddrinfo("127.2.3.4","65536",&hints,&a)==EAI_SERVICE&&!a);
    CHECK(getaddrinfo("127.2.3.4","http",&hints,&a)==EAI_NONAME&&!a);
    hints.ai_addrlen=1;CHECK(getaddrinfo("127.2.3.4",0,&hints,&a)==EAI_BADHINTS&&!a);hints.ai_addrlen=0;
    hints.ai_family=AF_UNIX;CHECK(getaddrinfo("127.2.3.4",0,&hints,&a)==EAI_FAMILY&&!a);hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_SEQPACKET;CHECK(getaddrinfo("127.2.3.4",0,&hints,&a)==EAI_SOCKTYPE&&!a);hints.ai_socktype=SOCK_STREAM;
    hints.ai_protocol=IPPROTO_UDP;CHECK(getaddrinfo("127.2.3.4",0,&hints,&a)==EAI_BADHINTS&&!a);hints.ai_protocol=0;
    const int badflags[]={AI_ALL,AI_V4MAPPED_CFG,AI_V4MAPPED,0x100000};
    for(unsigned i=0;i<sizeof(badflags)/sizeof(badflags[0]);++i){hints.ai_flags=badflags[i];CHECK(getaddrinfo("127.2.3.4",0,&hints,&a)==EAI_BADFLAGS&&!a);}
    CHECK(getaddrinfo(0,0,0,&a)==EAI_NONAME&&!a);
    errno=77;CHECK(!strcmp(gai_strerror(0),"Success")&&!strcmp(gai_strerror(EAI_FAMILY),"ai_family not supported")&&!strcmp(gai_strerror(-1),"Unknown error")&&errno==77);
    hints.ai_flags=AI_CANONNAME;CHECK(!getaddrinfo("example.com","443",&hints,&a));count=0;
    for(b=a;b;b=b->ai_next){CHECK(++count<=1024&&b->ai_family==AF_INET&&b->ai_addrlen==16&&b->ai_socktype==SOCK_STREAM);CHECK(((const unsigned char*)b->ai_addr)[2]==1&&((const unsigned char*)b->ai_addr)[3]==0xbb);}
    CHECK(count>0);freeaddrinfo(a);
    int e=getaddrinfo("cordial-addrinfo-probe.invalid","443",&hints,&a);CHECK((e==EAI_NONAME||e==EAI_NODATA)&&!a);
    hints.ai_flags=AI_NUMERICHOST;CHECK(!getaddrinfo("127.2.3.4","http",&hints,&a));CHECK(((const unsigned char*)a->ai_addr)[3]==80);freeaddrinfo(a);
    const char* services[]={"https","domain","ntp","tftp","www"};
    const int ports[]={443,53,123,69,80},types[]={SOCK_STREAM,SOCK_DGRAM,SOCK_DGRAM,SOCK_DGRAM,SOCK_STREAM};
    for(int i=0;i<5;++i){hints.ai_socktype=types[i];CHECK(!getaddrinfo("127.2.3.4",services[i],&hints,&a));
        const unsigned char* bytes=(const unsigned char*)a->ai_addr;CHECK(((bytes[2]<<8)|bytes[3])==ports[i]);
        char host[32],service[32];CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,host,sizeof(host),service,sizeof(service),NI_NUMERICHOST|(types[i]==SOCK_DGRAM?NI_DGRAM:0)));
        CHECK(!strcmp(host,"127.2.3.4")&&!strcmp(service,i==4?"http":services[i]));freeaddrinfo(a);
    }
    hints.ai_socktype=SOCK_STREAM;CHECK(getaddrinfo("127.2.3.4","tftp",&hints,&a)==EAI_SERVICE&&!a);
    CHECK(getaddrinfo("127.2.3.4","cordial-no-such-service",&hints,&a)==EAI_SERVICE&&!a);
    hints.ai_socktype=0;CHECK(!getaddrinfo("127.2.3.4","domain",&hints,&a));count=0;
    for(b=a;b;b=b->ai_next){CHECK(++count<=2&&((const unsigned char*)b->ai_addr)[3]==53);}CHECK(count==2);freeaddrinfo(a);
    hints.ai_family=AF_UNSPEC;hints.ai_socktype=SOCK_DGRAM;hints.ai_flags=AI_NUMERICHOST|AI_ADDRCONFIG;
    CHECK(!getaddrinfo("2001:db8::1234","4567",&hints,&a)&&a->ai_family==AF_INET6);freeaddrinfo(a);
    hints.ai_socktype=SOCK_STREAM;hints.ai_flags=AI_ADDRCONFIG;
    CHECK(!getaddrinfo("example.com","443",&hints,&a));count=0;
    for(b=a;b;b=b->ai_next){CHECK(++count<=1024&&(b->ai_family==AF_INET||b->ai_family==AF_INET6));cordial_addrinfo_configured_families|=b->ai_family==AF_INET?1:2;}
    CHECK(count>0);freeaddrinfo(a);
    hints.ai_family=AF_INET;hints.ai_flags=AI_NUMERICHOST;
    CHECK(!getaddrinfo("1.1.1.1","443",&hints,&a));char reverse_host[1025],reverse_service[32];
    CHECK(!getnameinfo(a->ai_addr,a->ai_addrlen,reverse_host,sizeof(reverse_host),reverse_service,sizeof(reverse_service),NI_NAMEREQD|NI_NUMERICSERV));
    CHECK(reverse_host[0]&&strcmp(reverse_host,"1.1.1.1")&&!strcmp(reverse_service,"443"));freeaddrinfo(a);
    pthread_t threads[4];for(int i=0;i<4;++i)CHECK(!pthread_create(&threads[i],0,worker,(void*)(intptr_t)i));
    for(int i=0;i<4;++i){void* status=(void*)1;CHECK(!pthread_join(threads[i],&status)&&!status);}
    return 0;
}
