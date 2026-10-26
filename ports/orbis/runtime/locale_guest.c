#include <locale.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <sched.h>
#include <wchar.h>
#include <time.h>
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

#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern int cordial_probe_locale_oom(int) __attribute__((weak));
static int ready,release;
static void* locale_worker(void* argument){
    unsigned id=(uintptr_t)argument;size_t width=id&1?4:1;
    locale_t own=newlocale(LC_ALL_MASK,width==4?"C.UTF-8":"C",0);
    locale_t old=own?uselocale(own):0;int error=!own;
    __atomic_add_fetch(&ready,1,__ATOMIC_RELEASE);
    while(!__atomic_load_n(&release,__ATOMIC_ACQUIRE))sched_yield();
    for(int i=0;i<512&&!error;++i){errno=77;if(MB_CUR_MAX!=width||uselocale(0)!=own||errno!=77)error=2;}
    if(own){uselocale(old);freelocale(own);}return (void*)(uintptr_t)error;
}
int cordial_locale_handles_test(void){
    CHECK(cordial_probe_locale_oom);
    locale_t original=uselocale(0);char global[16];strcpy(global,setlocale(LC_ALL,0));
    locale_t c=newlocale(LC_ALL_MASK,"C",0),u=newlocale(LC_ALL_MASK,"en_US.UTF-8",0);CHECK(c&&u);
    errno=77;CHECK(uselocale(c)==original&&MB_CUR_MAX==1&&errno==77);
    CHECK(uselocale(u)==c&&MB_CUR_MAX==4&&errno==77);CHECK(uselocale(0)==u);
    locale_t duplicate=duplocale(c);CHECK(duplicate&&duplicate!=c);uselocale(duplicate);CHECK(MB_CUR_MAX==1);
    locale_t changed=newlocale(LC_NUMERIC_MASK,"C.UTF-8",c);CHECK(changed&&changed!=c);uselocale(changed);CHECK(MB_CUR_MAX==4);uselocale(c);CHECK(MB_CUR_MAX==1);
    const char* names[]={"","C.UTF-8","C","POSIX"};for(unsigned i=0;i<4;++i){locale_t l=newlocale(0,names[i],0);CHECK(l);uselocale(l);CHECK(MB_CUR_MAX==(i<2?4:1));uselocale(c);freelocale(l);}
    errno=77;CHECK(!newlocale(LC_ALL_MASK,"sv_SE.UTF-8",0)&&errno==ENOENT);
    errno=77;CHECK(!newlocale(1<<LC_ALL,"C",0)&&errno==EINVAL);
    errno=77;CHECK(!newlocale(0,0,0)&&errno==EINVAL);
    errno=77;CHECK(!setlocale(-1,"C")&&errno==EINVAL);CHECK(!setlocale(13,"C")&&errno==EINVAL);
    errno=77;CHECK(!setlocale(LC_ALL,"missing")&&errno==ENOENT);
    CHECK(!cordial_probe_locale_oom(1));errno=77;
    CHECK(!newlocale(LC_ALL_MASK,"C",0)&&errno==ENOMEM);
    CHECK(!duplocale(u)&&errno==ENOMEM);CHECK(cordial_probe_locale_oom(0)==2);
    CHECK(MB_CUR_MAX==1);uselocale(LC_GLOBAL_LOCALE);CHECK(setlocale(LC_ALL,"C")&&MB_CUR_MAX==1);
    locale_t snapshot=duplocale(LC_GLOBAL_LOCALE);CHECK(snapshot);CHECK(setlocale(LC_ALL,"C.UTF-8")&&MB_CUR_MAX==4);
    uselocale(snapshot);CHECK(MB_CUR_MAX==1);uselocale(u);
    ready=release=0;pthread_t workers[4];int count=0,error=0;
    for(;count<4;++count)if(pthread_create(&workers[count],0,locale_worker,(void*)(uintptr_t)count)){error=1;break;}
    while(__atomic_load_n(&ready,__ATOMIC_ACQUIRE)<count)sched_yield();
    for(int i=0;i<64;++i){CHECK(setlocale(LC_ALL,i&1?"C":"C.UTF-8"));CHECK(MB_CUR_MAX==4);}
    __atomic_store_n(&release,1,__ATOMIC_RELEASE);
    for(int i=0;i<count;++i){void* result=0;if(pthread_join(workers[i],&result)||result)error=2;}CHECK(!error);
    char bytes[6];memset(bytes,0x5a,sizeof(bytes));errno=77;
    CHECK(strcoll_l("a","b",c)<0&&strcoll_l("a","a",u)==0);
    CHECK(strxfrm_l(0,"abc",0,c)==3&&strxfrm_l(bytes,"abc",2,u)==3&&bytes[0]=='a'&&bytes[1]=='b'&&bytes[2]==0x5a);
    CHECK(strxfrm_l(bytes,"abc",4,c)==3&&!strcmp(bytes,"abc")&&bytes[4]==0x5a);
    wchar_t a[]={0x20ac,0},b[]={0x1f642,0},wide[4]={11,11,11,11};
    CHECK(wcscoll_l(a,b,c)<0&&wcscoll_l(a,a,u)==0);
    CHECK(wcsxfrm_l(0,a,0,c)==1&&wcsxfrm_l(wide,b,1,u)==1&&wide[0]==0x1f642&&wide[1]==11);
    CHECK(wcsxfrm_l(wide,a,2,c)==1&&wide[0]==0x20ac&&wide[1]==0&&wide[2]==11);
    struct tm tm={.tm_year=126,.tm_mon=9,.tm_mday=26,.tm_hour=13,.tm_min=14,.tm_sec=15};char date[32];
    CHECK(strftime_l(date,sizeof(date),"%Y-%m-%d %H:%M:%S",&tm,u)==19&&!strcmp(date,"2026-10-26 13:14:15")&&errno==77);
    CHECK(setlocale(LC_ALL,global));uselocale(original);freelocale(c);freelocale(u);freelocale(duplicate);freelocale(changed);freelocale(snapshot);return 0;
}
