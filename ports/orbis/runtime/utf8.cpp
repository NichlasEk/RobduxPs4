#include "providers.h"
#include "utf8.h"
#include <climits>
extern "C" int* cordial_guest_errno();
namespace {
size_t guest_mbrlen(const char* s,size_t n,cordial::utf8::mbstate_t* p){static cordial::utf8::mbstate_t state{};return cordial::utf8::mbrtowc(nullptr,s,n,p?p:&state);}
int guest_mbtowc(wchar_t* wc,const char* s,size_t n){
    // Non-restartable conversion has no externally observable shift state.
    if(!s)return 0;
    cordial::utf8::mbstate_t state{};size_t result=cordial::utf8::mbrtowc(wc,s,n,&state);
    if(result==static_cast<size_t>(-2)){*cordial_guest_errno()=84;return -1;}
    return result==static_cast<size_t>(-1)?-1:static_cast<int>(result);
}
uint32_t guest_btowc(int c){return static_cast<unsigned>(c)<128?static_cast<uint32_t>(c):UINT32_MAX;}
int guest_wctob(uint32_t c){return c<128?static_cast<int>(c):-1;}
}
namespace cordial {
Symbols utf8_symbols(){return {
#define UTF8(name) {#name,reinterpret_cast<void*>(&utf8::name)},
UTF8(mbrtowc) UTF8(mbsinit) UTF8(mbsnrtowcs) UTF8(mbsrtowcs)
UTF8(wcrtomb) UTF8(wcsnrtombs) UTF8(wcsrtombs)
#undef UTF8
{"mbrlen",reinterpret_cast<void*>(&guest_mbrlen)},
{"mbtowc",reinterpret_cast<void*>(&guest_mbtowc)},
{"btowc",reinterpret_cast<void*>(&guest_btowc)},
{"wctob",reinterpret_cast<void*>(&guest_wctob)}
};}
}
