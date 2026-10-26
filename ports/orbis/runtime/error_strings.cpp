#include "providers.h"
#include "error_strings.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
extern "C" char* cordial_guest_error_buffer();
namespace {
const char* known(int number){
    switch(number){
#define ANDROID_ERROR(number,description) case number:return description;
#include "../third_party/bionic/error_strings.inc"
#undef ANDROID_ERROR
    default:return nullptr;
    }
}
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
int bridge_strerror_r(int number,char* output,size_t capacity){
    NativeError saved;char unknown[64];const char* message=known(number);
    if(!message){std::snprintf(unknown,sizeof(unknown),"Unknown error %d",number);message=unknown;}
    const size_t length=std::strlen(message);
    if(capacity){
        const size_t copied=length<capacity?length:capacity-1;
        std::memcpy(output,message,copied);output[copied]=0;
    }
    return length>=capacity?34:0; // Android ERANGE is a return code, not errno.
}
char* bridge___gnu_strerror_r(int number,char* output,size_t capacity){
    // Bionic's GNU ABI always returns the caller's buffer, even on truncation.
    bridge_strerror_r(number,output,capacity);return output;
}
char* bridge_strerror(int number){
    NativeError saved;
    if(const char* message=known(number))return const_cast<char*>(message);
    char* output=cordial_guest_error_buffer();bridge_strerror_r(number,output,64);return output;
}
char* bridge_strerror_l(int number,void*){return bridge_strerror(number);}
}
namespace cordial {
const char* android_error_text(int number){return bridge_strerror(number);}
Symbols error_string_symbols(){return {
#define ERROR_STRING(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    ERROR_STRING(strerror) ERROR_STRING(strerror_r) ERROR_STRING(__gnu_strerror_r) ERROR_STRING(strerror_l)
#undef ERROR_STRING
};}
}
