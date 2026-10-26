#include "providers.h"
#include <cstddef>
#include <cstdint>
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
AndroidLconv* guest_localeconv(){return &conversion;}
}
namespace cordial {
Symbols locale_symbols(){return {{"localeconv",reinterpret_cast<void*>(&guest_localeconv)}};}
}
