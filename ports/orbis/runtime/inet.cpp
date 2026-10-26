#include "inet.h"
#include "error.h"
#include <arpa/inet.h>
#include <cstring>
extern "C" int* cordial_guest_errno();
namespace {
struct Error {int saved=errno;~Error(){errno=saved;}};
int family(int af){return af==2?AF_INET:af==10?AF_INET6:-1;}
int parse(int af,const char* text,void* out){
    Error guard;int native=family(af);
    if(native<0){*cordial_guest_errno()=97;return -1;}
    unsigned char bytes[16];errno=0;
    int result=::inet_pton(native,text,bytes);
    if(result==1)std::memcpy(out,bytes,af==2?4:16);
    else if(result<0)*cordial_guest_errno()=cordial::guest_error(errno,false);
    return result;
}
const char* format(int af,const void* bytes,char* out,unsigned int size){
    Error guard;int native=family(af);
    if(native<0){*cordial_guest_errno()=97;return nullptr;}
    // Format locally so short buffers retain their original contents.
    char text[INET6_ADDRSTRLEN];errno=0;
    if(!::inet_ntop(native,bytes,text,sizeof(text))){*cordial_guest_errno()=cordial::guest_error(errno,false);return nullptr;}
    size_t needed=std::strlen(text)+1;
    if(size<needed){*cordial_guest_errno()=28;return nullptr;}
    std::memcpy(out,text,needed);return out;
}
}
namespace cordial {Symbols inet_symbols(){return {{"inet_pton",reinterpret_cast<void*>(&parse)},{"inet_ntop",reinterpret_cast<void*>(&format)}};}}
