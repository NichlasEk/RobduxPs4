#include <locale.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
_Static_assert(sizeof(struct lconv)==96 && _Alignof(struct lconv)==8,"NDK locale layout");
_Static_assert(offsetof(struct lconv,negative_sign)==72 && offsetof(struct lconv,int_frac_digits)==80 && offsetof(struct lconv,int_n_sign_posn)==93,"NDK locale field offsets");
_Static_assert(CHAR_MAX==127,"Android x86-64 char sentinel");
int cordial_locale_test(void){
    int saved=errno;struct lconv* first=localeconv();if(!first)return 1;
    const char* stable[]={first->decimal_point,first->thousands_sep,first->grouping,first->int_curr_symbol,first->currency_symbol,first->mon_decimal_point,first->mon_thousands_sep,first->mon_grouping,first->positive_sign,first->negative_sign};
    for(unsigned round=0;round<32;++round){
        struct lconv* p=localeconv();if(p!=first || ((uintptr_t)p&7))return 2;
        const char* strings[]={p->decimal_point,p->thousands_sep,p->grouping,p->int_curr_symbol,p->currency_symbol,p->mon_decimal_point,p->mon_thousands_sep,p->mon_grouping,p->positive_sign,p->negative_sign};
        for(unsigned i=0;i<10;++i)if(!strings[i] || strings[i]!=stable[i] || strcmp(strings[i],i?"":"."))return 10+i;
        const char flags[]={p->int_frac_digits,p->frac_digits,p->p_cs_precedes,p->p_sep_by_space,p->n_cs_precedes,p->n_sep_by_space,p->p_sign_posn,p->n_sign_posn,p->int_p_cs_precedes,p->int_p_sep_by_space,p->int_n_cs_precedes,p->int_n_sep_by_space,p->int_p_sign_posn,p->int_n_sign_posn};
        for(unsigned i=0;i<14;++i)if(flags[i]!=CHAR_MAX)return 30+i;
    }
    return errno==saved?0:50;
}
