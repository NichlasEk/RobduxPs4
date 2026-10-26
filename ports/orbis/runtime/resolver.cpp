#include "providers.h"
#include "pthread_abi.h"
#include "error.h"
#include <netdb.h>
#include <cerrno>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#ifdef CORDIAL_ORBIS
#include <orbis/Net.h>
#include <orbis/Sysmodule.h>
#endif
extern "C" int* cordial_guest_errno();
extern "C" int* cordial_guest_h_errno();
extern "C" int cordial_native_network_ready();
namespace {
struct GuestHost {char* name;char** aliases;int family;int length;char** addresses;};
static_assert(sizeof(GuestHost)==32&&offsetof(GuestHost,addresses)==24,"Android x86-64 hostent ABI");
struct State {hostent native;GuestHost guest;char* buffer;size_t capacity;};
int32_t once;int key;
void destroy(void* p){auto* s=static_cast<State*>(p);std::free(s->buffer);std::free(s);}
void initialize(){if(cordial_guest_key_create(&key,destroy))std::abort();}
State* state(){
    if(cordial_guest_once(&once,initialize))std::abort();
    auto* s=static_cast<State*>(cordial_guest_getspecific(key));
    if(!s){s=static_cast<State*>(std::calloc(1,sizeof(State)));if(!s)return nullptr;
        if(cordial_guest_setspecific(key,s)){std::free(s);return nullptr;}}
    return s;
}
struct Error {int saved=errno;~Error(){errno=saved;}};
#ifdef CORDIAL_ORBIS
int32_t network_once;int network_error;
void initialize_network(){
    int rc=sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
    if(rc<0){network_error=1;return;}
    rc=sceNetInit();
    // No other code owns network initialization in this native port yet.
    if(rc<0)network_error=1;
}
#endif
GuestHost* lookup(const char* name){
    Error saved;int* error=cordial_guest_h_errno();
    if(!name){*error=3;*cordial_guest_errno()=22;return nullptr;}
    if(!cordial_native_network_ready()){*error=2;*cordial_guest_errno()=5;return nullptr;}
    State* s=state();if(!s){*error=-1;*cordial_guest_errno()=12;return nullptr;}
    hostent* result=nullptr;int resolver_error=0,rc;
    do{
        if(!s->capacity){s->buffer=static_cast<char*>(std::malloc(1024));if(!s->buffer){*error=-1;*cordial_guest_errno()=12;return nullptr;}s->capacity=1024;}
        errno=0;rc=::gethostbyname_r(name,&s->native,s->buffer,s->capacity,&result,&resolver_error);
        if(rc!=ERANGE)break;
        if(s->capacity>=1024*1024){*error=-1;*cordial_guest_errno()=34;return nullptr;}
        char* next=static_cast<char*>(std::realloc(s->buffer,s->capacity*2));
        if(!next){*error=-1;*cordial_guest_errno()=12;return nullptr;}
        s->buffer=next;s->capacity*=2;
    }while(true);
    *error=resolver_error;
    if(rc||!result){if(resolver_error==-1)*cordial_guest_errno()=cordial::guest_error(rc?rc:(errno?errno:EIO),false);return nullptr;}
    if(result->h_addrtype!=AF_INET||result->h_length!=4){*error=3;return nullptr;}
    s->guest={result->h_name,result->h_aliases,2,4,result->h_addr_list};
    return &s->guest;
}
}
extern "C" int cordial_native_network_ready(){
    Error saved;
#ifdef CORDIAL_ORBIS
    return cordial_guest_once(&network_once,initialize_network)==0&&!network_error;
#else
    return 1;
#endif
}
namespace cordial {
Symbols resolver_symbols(){return {{"gethostbyname",reinterpret_cast<void*>(&lookup)},
    {"__get_h_errno",reinterpret_cast<void*>(&cordial_guest_h_errno)}};}
}
