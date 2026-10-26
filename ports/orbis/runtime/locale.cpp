#include "providers.h"
#include <cstddef>
#include <cstdint>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <cerrno>
extern "C" int* cordial_guest_errno();
extern "C" void** cordial_guest_locale_slot();
namespace {
// Bionic localeconv always exposes C formatting, including its UTF-8 locales.
// Keep the Android x86-64 layout separate from the native libc's lconv ABI.
struct AndroidLconv {
    char *decimal_point,*thousands_sep,*grouping,*int_curr_symbol,*currency_symbol;
    char *mon_decimal_point,*mon_thousands_sep,*mon_grouping,*positive_sign,*negative_sign;
    int8_t int_frac_digits,frac_digits,p_cs_precedes,p_sep_by_space,n_cs_precedes,n_sep_by_space;
    int8_t p_sign_posn,n_sign_posn,int_p_cs_precedes,int_p_sep_by_space,int_n_cs_precedes,int_n_sep_by_space,int_p_sign_posn,int_n_sign_posn;
};
static_assert(sizeof(void*)==8 && sizeof(AndroidLconv)==96 && alignof(AndroidLconv)==8,"Android x86-64 locale ABI");
static_assert(offsetof(AndroidLconv,negative_sign)==72 && offsetof(AndroidLconv,int_frac_digits)==80 && offsetof(AndroidLconv,int_n_sign_posn)==93,"Android locale field offsets");
char decimal_point[]=".";
char unavailable[]="";
// Constant initialisation avoids lazy allocation, errno changes and first-call
// races. As with Bionic, callers must not modify the returned structure/strings.
AndroidLconv conversion={decimal_point,unavailable,unavailable,unavailable,unavailable,
    unavailable,unavailable,unavailable,unavailable,unavailable,
    127,127,127,127,127,127,127,127,127,127,127,127,127,127};
struct Locale {size_t width;};
std::atomic<bool> global_utf8{true};
void* global_locale(){return reinterpret_cast<void*>(static_cast<intptr_t>(-1));}
struct Error {int saved=errno;~Error(){errno=saved;}};
bool supported(const char* s){return !*s||!std::strcmp(s,"C")||!std::strcmp(s,"POSIX")||!std::strcmp(s,"C.UTF-8")||!std::strcmp(s,"en_US.UTF-8");}
bool unicode(const char* s){return !*s||std::strstr(s,"UTF-8");}
void* allocate_locale(size_t width){
    auto* p=static_cast<Locale*>(std::malloc(sizeof(Locale)));
    if(p)p->width=width;else *cordial_guest_errno()=12;return p;
}
void* guest_uselocale(void* value){Error saved;void** slot=cordial_guest_locale_slot();void* old=*slot?*slot:global_locale();if(value)*slot=value;return old;}
size_t locale_width(void* value){return value==global_locale()?(global_utf8.load()?4:1):static_cast<Locale*>(value)->width;}
size_t guest_mb_cur_max(){return locale_width(guest_uselocale(nullptr));}
void* guest_newlocale(int mask,const char* name,void*){
    Error saved;
    if((mask&~0x1fbf)||!name){*cordial_guest_errno()=22;return nullptr;}
    if(!supported(name)){*cordial_guest_errno()=2;return nullptr;}
    // Bionic supports C formatting only and ignores the base argument.
    return allocate_locale(unicode(name)?4:1);
}
void guest_freelocale(void* value){Error saved;std::free(value);}
void* guest_duplocale(void* value){Error saved;return allocate_locale(locale_width(value));}
char* guest_setlocale(int category,const char* name){
    Error saved;static char c[]="C",utf8[]="C.UTF-8";
    if(category<0||category>12){*cordial_guest_errno()=22;return nullptr;}
    if(name){if(!supported(name)){*cordial_guest_errno()=2;return nullptr;}global_utf8.store(unicode(name));}
    return global_utf8.load()?utf8:c;
}
int guest_strcoll_l(const char* a,const char* b,void*){return std::strcmp(a,b);}
size_t guest_strxfrm_l(char* out,const char* input,size_t n,void*){size_t length=std::strlen(input);size_t copied=length<n?length+1:n;if(copied)std::memcpy(out,input,copied);return length;}
int guest_wcscoll_l(const wchar_t* a,const wchar_t* b,void*){while(*a&&*a==*b){++a;++b;}return *a==*b?0:*a<*b?-1:1;}
size_t guest_wcsxfrm_l(wchar_t* out,const wchar_t* input,size_t n,void*){size_t length=0;while(input[length])++length;size_t copied=length<n?length+1:n;for(size_t i=0;i<copied;++i)out[i]=input[i];return length;}
AndroidLconv* guest_localeconv(){return &conversion;}
}
namespace cordial {
Symbols locale_symbols(){return {
{"localeconv",reinterpret_cast<void*>(&guest_localeconv)},
{"newlocale",reinterpret_cast<void*>(&guest_newlocale)},
{"freelocale",reinterpret_cast<void*>(&guest_freelocale)},
{"uselocale",reinterpret_cast<void*>(&guest_uselocale)},
{"duplocale",reinterpret_cast<void*>(&guest_duplocale)},
{"setlocale",reinterpret_cast<void*>(&guest_setlocale)},
{"__ctype_get_mb_cur_max",reinterpret_cast<void*>(&guest_mb_cur_max)},
{"strcoll_l",reinterpret_cast<void*>(&guest_strcoll_l)},
{"strxfrm_l",reinterpret_cast<void*>(&guest_strxfrm_l)},
{"wcscoll_l",reinterpret_cast<void*>(&guest_wcscoll_l)},
{"wcsxfrm_l",reinterpret_cast<void*>(&guest_wcsxfrm_l)}
};}
}
