#include "native_network_trace.h"
#include "providers.h"
#include "error.h"
#include "socket_address.h"
#include <netdb.h>
#include <cstdlib>
#include <climits>
#include <algorithm>
#include <cstdio>
extern "C" int* cordial_guest_errno();
extern "C" int cordial_native_network_ready();
namespace {
#include "../third_party/bionic/services.h"
struct Service {
    const unsigned char* name;size_t length;unsigned port;int type;
    const unsigned char* aliases;unsigned alias_count;
};
struct Services {
    const unsigned char* cursor=reinterpret_cast<const unsigned char*>(_services);
    const unsigned char* end=cursor+sizeof(_services);
    bool next(Service& s){
        if(cursor>=end||!*cursor)return false;
        s.length=*cursor++;if(size_t(end-cursor)<s.length+4)return false;
        s.name=cursor;cursor+=s.length;s.port=(unsigned(cursor[0])<<8)|cursor[1];
        s.type=cursor[2]=='t'?1:cursor[2]=='u'?2:0;cursor+=3;
        s.alias_count=*cursor++;s.aliases=cursor;
        for(unsigned i=0;i<s.alias_count;++i){if(cursor>=end)return false;unsigned n=*cursor++;if(size_t(end-cursor)<n)return false;cursor+=n;}
        return s.type!=0;
    }
};
int service_port(const char* name,int type){
    size_t size=std::strlen(name);Services entries;Service s;
    while(entries.next(s)){
        if(s.type!=type)continue;
        if(size==s.length&&!std::memcmp(name,s.name,size))return s.port;
        auto* p=s.aliases;
        for(unsigned i=0;i<s.alias_count;++i){unsigned n=*p++;if(n==size&&!std::memcmp(name,p,n))return s.port;p+=n;}
    }return -1;
}
bool service_name(unsigned port,int type,char* out,size_t capacity){
    Services entries;Service s;
    while(entries.next(s))if(s.port==port&&s.type==type&&s.length<capacity){std::memcpy(out,s.name,s.length);out[s.length]=0;return true;}
    return false;
}
struct GuestInfo {int32_t flags,family,type,protocol;uint32_t length;char* canon;void* address;GuestInfo* next;};
static_assert(sizeof(GuestInfo)==48&&offsetof(GuestInfo,canon)==24&&offsetof(GuestInfo,address)==32&&offsetof(GuestInfo,next)==40,"Android addrinfo ABI");
struct Node {GuestInfo info;unsigned char address[28];};
struct Error {int saved=errno;~Error(){errno=saved;}};
int translate(int code){
    switch(code){
        case 0:return 0;
        case EAI_BADFLAGS:return 3;case EAI_NONAME:return 8;case EAI_AGAIN:return 2;
        case EAI_FAIL:return 4;case EAI_FAMILY:return 5;case EAI_SOCKTYPE:return 10;
        case EAI_SERVICE:return 9;case EAI_MEMORY:return 6;case EAI_OVERFLOW:return 14;
        case EAI_SYSTEM:*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return 11;
#ifdef EAI_NODATA
        case EAI_NODATA:return 7;
#endif
#ifdef EAI_ADDRFAMILY
        case EAI_ADDRFAMILY:return 1;
#endif
        default:return 4;
    }
}
void release(GuestInfo* info){while(info){auto* next=info->next;std::free(info->canon);std::free(info);info=next;}}
void guest_free(GuestInfo* info){Error error;release(info);}
struct NativeList {addrinfo* value=nullptr;~NativeList(){if(value)::freeaddrinfo(value);}};
struct GuestList {GuestInfo* value=nullptr;~GuestList(){release(value);}};
int lookup_impl(const char* node,const char* service,const void* hints,GuestInfo** result){
    Error error;if(!result){*cordial_guest_errno()=14;return 11;}*result=nullptr;
    if(!node&&!service)return 8;
    GuestInfo request{};if(hints)std::memcpy(&request,hints,sizeof(request));
    if(request.length||request.canon||request.address||request.next)return 12;
    // AI_ALL/V4MAPPED/V4MAPPED_CFG are declared by bionic but excluded from AI_MASK.
    if(request.flags&~0x40f)return 3;
    if(request.family!=0&&request.family!=2&&request.family!=10)return 5;
    if(request.type!=0&&request.type!=1&&request.type!=2&&request.type!=3)return 10;
    if(request.protocol&&((request.type==1&&request.protocol!=6)||(request.type==2&&request.protocol!=17)))return 12;
    if(service&&request.type==3)return 9;
    bool named_service=false;int ports[3]={-1,-1,-1};
    if(service){
        char* end=nullptr;errno=0;unsigned long port=std::strtoul(service,&end,10);
        if(*service&&end!=service&&!*end&&!errno&&port<=UINT_MAX){if(port>65535)return 9;}
        else {
            if(request.flags&8)return 8;named_service=true;
            if((!request.type||request.type==1)&&(!request.protocol||request.protocol==6))ports[1]=service_port(service,1);
            if((!request.type||request.type==2)&&(!request.protocol||request.protocol==17))ports[2]=service_port(service,2);
            if(ports[1]<0&&ports[2]<0)return 9;
        }
    }
    if(!cordial_native_network_ready()){*cordial_guest_errno()=5;return 11;}
    addrinfo native{};native.ai_family=request.family?cordial::net::family(request.family):AF_UNSPEC;
    native.ai_socktype=request.type;native.ai_protocol=request.protocol;
    native.ai_flags=((request.flags&1)?AI_PASSIVE:0)|((request.flags&2)&&node?AI_CANONNAME:0)|
        ((request.flags&4)?AI_NUMERICHOST:0)|((request.flags&8)?AI_NUMERICSERV:0);
    // Resolve names using Android's bundled database, then ask the native
    // resolver only for numeric ports. /etc/services is absent on this target.
    const char* native_service=named_service?"0":service;
    if(named_service)native.ai_flags|=AI_NUMERICSERV;
    NativeList answer;
    // Numeric/null nodes are resolved before ADDRCONFIG, as in bionic. Always
    // pass explicit hints: glibc's null-hints defaults differ from Android's.
    const int flags=native.ai_flags;native.ai_flags|=AI_NUMERICHOST;
    errno=0;int rc=::getaddrinfo(node,native_service,&native,&answer.value);
    if(rc==EAI_NONAME&&!(request.flags&4)){
        if(answer.value){::freeaddrinfo(answer.value);answer.value=nullptr;}
        native.ai_flags=flags;
        // Name lookup uses the native configured-family policy. Android's
        // per-network route/connectivity policy is not yet reproduced.
        if((request.flags&0x400)&&!request.family)native.ai_flags|=AI_ADDRCONFIG;
        errno=0;rc=::getaddrinfo(node,native_service,&native,&answer.value);
    }
    if(rc)return translate(rc);if(!answer.value)return 4;
    GuestList list;GuestInfo** tail=&list.value;unsigned count=0;
    for(const addrinfo* item=answer.value;item;item=item->ai_next){
        if(++count>1024)return 6;
        // Android does not include raw sockets when socktype is unspecified.
        if(!request.type&&item->ai_socktype==SOCK_RAW)continue;
        if(named_service&&(item->ai_socktype<1||item->ai_socktype>2||ports[item->ai_socktype]<0))continue;
        uint16_t family=item->ai_family==AF_INET?2:item->ai_family==AF_INET6?10:0;
        if(!family||!item->ai_addr)return 5;
        const uint32_t needed=family==2?16:28;
        if(item->ai_addrlen<needed||item->ai_addrlen>sizeof(cordial::net::Address))return 4;
        auto* entry=static_cast<Node*>(std::calloc(1,sizeof(Node)));if(!entry)return 6;
        *tail=&entry->info;tail=&entry->info.next;
        cordial::net::Address address{};std::memcpy(&address,item->ai_addr,item->ai_addrlen);
        uint32_t capacity=needed;if(cordial::net::output(address,item->ai_addrlen,entry->address,&capacity))return 4;
        if(named_service){unsigned port=ports[item->ai_socktype];entry->address[2]=port>>8;entry->address[3]=port&255;}
        entry->info={request.flags,family,item->ai_socktype,item->ai_protocol,needed,nullptr,entry->address,nullptr};
        if(item->ai_canonname){
            size_t size=::strnlen(item->ai_canonname,1025);if(size==1025)return 14;
            entry->info.canon=static_cast<char*>(std::malloc(size+1));if(!entry->info.canon)return 6;
            std::memcpy(entry->info.canon,item->ai_canonname,size+1);
        }
    }
    if(!list.value)return 8;*result=list.value;list.value=nullptr;return 0;
}
const char* description(int code){
    switch(code){
#define ANDROID_GAI_ERROR(number,text) case number:return text;
#include "../third_party/bionic/gai_errors.inc"
#undef ANDROID_GAI_ERROR
        default:return "Unknown error";
    }
}
int reverse(const void* source,uint32_t length,char* host,size_t host_size,char* service,size_t service_size,int flags){
    Error error;if(!source)return 4;if(flags&~0x1f)return 3;
    cordial::net::Address address{};socklen_t size;
    if(cordial::net::input(source,std::min(length,uint32_t(128)),address,size))return 5;
    const bool want_host=host&&host_size,want_service=service&&service_size;
    if(!want_host&&!want_service)return 0;
    if(!cordial_native_network_ready()){*cordial_guest_errno()=5;return 11;}
    int native=((flags&2)?NI_NUMERICHOST:0)|((flags&4)?NI_NAMEREQD:0)|
        ((flags&8)?NI_NUMERICSERV:0)|((flags&16)?NI_DGRAM:0);
    // Bionic accepts but ignores NI_NOFQDN. Service is written before hostname
    // processing, including when the latter fails or its buffer is too small.
    if(want_service){
        char text[256]{};unsigned port=(unsigned(address.bytes[2])<<8)|address.bytes[3];
        if((flags&8)||!service_name(port,(flags&16)?2:1,text,sizeof(text)))std::snprintf(text,sizeof(text),"%u",port);
        size_t needed=std::strlen(text)+1;if(needed>service_size)return 6;
        std::memcpy(service,text,needed);
    }
    if(!want_host)return 0;
    bool numeric=flags&2;
    if(address.base.sa_family==AF_INET){const auto* ip=reinterpret_cast<const unsigned char*>(&address.v4.sin_addr);numeric|=ip[0]==0||ip[0]>=224;}
    else {
        const auto& ip=address.v6.sin6_addr;
        const unsigned char wkp[12]={0,0x64,0xff,0x9b};
        numeric|=IN6_IS_ADDR_LINKLOCAL(&ip)||IN6_IS_ADDR_MULTICAST(&ip)||
            (ip.s6_addr[0]==0&&!IN6_IS_ADDR_LOOPBACK(&ip)&&!IN6_IS_ADDR_V4MAPPED(&ip)&&std::memcmp(ip.s6_addr,wkp,12));
    }
    if(numeric&&(flags&4))return 8;if(numeric)native|=NI_NUMERICHOST;
    char text[1025]{};errno=0;int rc=::getnameinfo(&address.base,size,text,sizeof(text),nullptr,0,native);
    if(rc)return translate(rc);size_t needed=std::strlen(text)+1;
    if(needed>host_size)return address.base.sa_family==AF_INET6&&(numeric||std::strchr(text,':'))?14:6;
    std::memcpy(host,text,needed);return 0;
}
}
namespace {
int lookup(const char* node,const char* service,const void* hints,GuestInfo** result){
 NET_NOTE("guest_dns_enter",0,0);
 int rc=lookup_impl(node,service,hints,result);NET_NOTE("guest_dns_result",rc,rc==11?*cordial_guest_errno():0);return rc;
}
}

namespace cordial {
Symbols addrinfo_symbols(){return {{"getaddrinfo",reinterpret_cast<void*>(&lookup)},
    {"freeaddrinfo",reinterpret_cast<void*>(&guest_free)},{"gai_strerror",reinterpret_cast<void*>(&description)},
    {"getnameinfo",reinterpret_cast<void*>(&reverse)}};}
}
