#include "providers.h"
#include <cwchar>
#include <climits>
#include <cstdint>
#include <cstring>
#include <cstdlib>
static_assert(sizeof(wchar_t)==4&&WCHAR_MIN==INT_MIN&&WCHAR_MAX==INT_MAX,"Android signed 32-bit code-unit ABI");
namespace {
// The installed SDK headers say wchar_t is 32-bit, but the actual libc wide
// objects use 16-bit loads/strides. Never call those native wide functions.
size_t bytes(size_t count){if(count>SIZE_MAX/sizeof(wchar_t))std::abort();return count*sizeof(wchar_t);}
wchar_t* bridge_wmemchr(const wchar_t* p,wchar_t c,size_t n){
    for(size_t i=0;i<n;++i)if(p[i]==c)return const_cast<wchar_t*>(p+i);
    return nullptr;
}
int bridge_wmemcmp(const wchar_t* a,const wchar_t* b,size_t n){
    for(size_t i=0;i<n;++i)if(a[i]!=b[i])return a[i]<b[i]?-1:1;
    return 0;
}
wchar_t* bridge_wmemcpy(wchar_t* to,const wchar_t* from,size_t n){std::memcpy(to,from,bytes(n));return to;}
wchar_t* bridge_wmemmove(wchar_t* to,const wchar_t* from,size_t n){std::memmove(to,from,bytes(n));return to;}
wchar_t* bridge_wmemset(wchar_t* to,wchar_t c,size_t n){for(size_t i=0;i<n;++i)to[i]=c;return to;}
size_t bridge_wcslen(const wchar_t* p){size_t n=0;while(p[n])++n;return n;}
}
namespace cordial {
Symbols wide_memory_symbols(){return {
#define WIDE(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    WIDE(wmemchr) WIDE(wmemcmp) WIDE(wmemcpy) WIDE(wmemmove) WIDE(wmemset) WIDE(wcslen)
#undef WIDE
};}
}
