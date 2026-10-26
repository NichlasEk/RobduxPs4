#define _GNU_SOURCE
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <float.h>
#include <stdint.h>
#include <string.h>
#include <locale.h>
#include <stddef.h>
#include <malloc.h>
#include <pthread.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
// NDK headers rename the locale variants to their ordinary symbols. Explicit
// ABI declarations also exercise legacy clients that import the _l names.
extern long imported_strtol_l(const char*,char**,int,locale_t) __asm__("strtol_l");
extern long long imported_strtoll_l(const char*,char**,int,locale_t) __asm__("strtoll_l");
extern unsigned long imported_strtoul_l(const char*,char**,int,locale_t) __asm__("strtoul_l");
extern unsigned long long imported_strtoull_l(const char*,char**,int,locale_t) __asm__("strtoull_l");
// Explicit imported declarations avoid testing NDK inline ctype definitions.
extern int imported_space(int) __asm__("isspace");
extern int imported_lower(int) __asm__("tolower");
static int characters(void){
    const char upper[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ",lower[]="abcdefghijklmnopqrstuvwxyz";
    const int spaces[]={9,10,11,12,13,32};
    for(int c=-256;c<=511;++c){
        int expected_space=0,expected_lower=c;
        for(unsigned i=0;i<sizeof(spaces)/sizeof(spaces[0]);++i)if(c==spaces[i])expected_space=1;
        for(unsigned i=0;i<26;++i)if(c==upper[i])expected_lower=lower[i];
        errno=77;CHECK(imported_space(c)==expected_space&&imported_lower(c)==expected_lower&&errno==77);
    }
    errno=77;CHECK(!imported_space(INT_MIN)&&!imported_space(INT_MAX));
    CHECK(imported_lower(INT_MIN)==INT_MIN&&imported_lower(INT_MAX)==INT_MAX&&errno==77);
    return 0;
}
static int division(void){
    _Static_assert(sizeof(long)==8 && sizeof(ldiv_t)==16 && _Alignof(ldiv_t)==8 && offsetof(ldiv_t,quot)==0 && offsetof(ldiv_t,rem)==8,"Android ldiv ABI");
    const struct {long n,d,q,r;} cases[]={
        {17,5,3,2},{-17,5,-3,-2},{17,-5,-3,2},{-17,-5,3,-2},
        {0,-7,0,0},{3,9,0,3},{-3,9,0,-3},{20,5,4,0},
        {LONG_MAX,3,3074457345618258602L,1},
        {LONG_MIN,3,-3074457345618258602L,-2},
        {LONG_MIN,1,LONG_MIN,0},{LONG_MAX,-1,-LONG_MAX,0},
        {LONG_MIN,LONG_MIN,1,0},{LONG_MAX,LONG_MIN,0,LONG_MAX},
        {0x100000003L,2,0x80000001L,1}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
        struct {uint64_t before;ldiv_t value;uint64_t after;} out={123,{0,0},456};
        errno=77;out.value=ldiv(cases[i].n,cases[i].d);
        CHECK(out.value.quot==cases[i].q && out.value.rem==cases[i].r);
        CHECK(errno==77 && out.before==123 && out.after==456);
    }
    return 0;
}
extern void* cordial_probe_foreign_alloc(size_t) __attribute__((weak));
static void* heap_worker(void* argument){
    uintptr_t id=(uintptr_t)argument;
    for(unsigned i=0;i<64;++i){
        size_t n=32+i*17+id;errno=77;unsigned char* p=malloc(n);
        if(!p || errno!=77 || malloc_usable_size(p)<n)return (void*)1;
        memset(p,(int)(id+1),n);
        unsigned char* next=realloc(p,n*2);if(!next){free(p);return (void*)2;}
        for(size_t j=0;j<n;++j)if(next[j]!=id+1){free(next);return (void*)3;}
        struct mallinfo m=mallinfo();if(m.uordblks>m.arena+m.hblkhd){free(next);return (void*)4;}
        free(next);
    }
    return 0;
}
static int heap_test(void){
    _Static_assert(sizeof(struct mallinfo)==80 && offsetof(struct mallinfo,uordblks)==56,"Android mallinfo ABI");
    void* warm=malloc(16);CHECK(warm);free(warm);
    errno=77;struct mallinfo before=mallinfo();CHECK(errno==77);
    unsigned char* p=malloc(1024*1024);CHECK(p && errno==77 && malloc_usable_size(p)>=1024*1024);
    memset(p,0x5a,1024*1024);
    struct {uint64_t before;struct mallinfo value;uint64_t after;} out={123,{0},456};
    out.value=mallinfo();CHECK(out.before==123 && out.after==456 && errno==77);
    CHECK(out.value.uordblks>=before.uordblks+1024*1024 && out.value.usmblks>=out.value.uordblks);
    volatile size_t huge=SIZE_MAX;
    CHECK(realloc(p,huge)==0 && errno==ENOMEM);
    for(size_t i=0;i<1024*1024;++i)CHECK(p[i]==0x5a);
    errno=77;unsigned char* grown=realloc(p,2*1024*1024);CHECK(grown && errno==77);
    for(size_t i=0;i<1024*1024;++i)CHECK(grown[i]==0x5a);
    size_t peak=mallinfo().uordblks;free(grown);CHECK(errno==77);
    CHECK(mallinfo().uordblks+1024*1024<=peak);
    errno=77;unsigned char* zero=calloc(257,13);CHECK(zero && errno==77);
    for(unsigned i=0;i<257*13;++i)CHECK(zero[i]==0);
    CHECK(realloc(zero,0)==0 && errno==77);
    CHECK(calloc(huge,2)==0 && errno==ENOMEM);errno=77;
    CHECK(malloc_usable_size(0)==0);free(0);CHECK(errno==77);
    CHECK(cordial_probe_foreign_alloc);void* foreign=cordial_probe_foreign_alloc(128);CHECK(foreign);
    memset(foreign,0x36,128);void* resized=realloc(foreign,256);CHECK(resized && malloc_usable_size(resized)>=256);
    for(unsigned i=0;i<128;++i)CHECK(((unsigned char*)resized)[i]==0x36);free(resized);
    pthread_t threads[4];int created=0,error=0;
    for(;created<4;++created)if(pthread_create(&threads[created],0,heap_worker,(void*)(uintptr_t)created)){error=1;break;}
    for(int i=0;i<created;++i){void* result=0;if(pthread_join(threads[i],&result)||result)error=2;}
    CHECK(!error);return 0;
}
int cordial_numbers_test(void){
    int heap_result=heap_test();if(heap_result)return heap_result;
    int division_result=division();if(division_result)return division_result;
    int character_result=characters();if(character_result)return character_result;
    char* end;const char* s;
    errno=77;CHECK(atoi(" \t-123tail")==-123&&atol("+2147483648!")==2147483648L&&atoll("-9223372036854775808")==LLONG_MIN&&errno==77);
    CHECK(atof("1.25tail")==1.25&&errno==77);
    s=" \t-0x7f!";CHECK(strtol(s,&end,0)==-127&&end==s+7&&errno==77);
    s="-0b101tail";CHECK(strtol(s,&end,0)==-5&&end==s+6&&errno==77);
    s="0B11!";CHECK(strtoul(s,&end,2)==3&&end==s+4&&errno==77);
    s="0b2";CHECK(strtol(s,&end,0)==0&&end==s&&errno==77);
    s="0779";CHECK(strtoul(s,&end,0)==63&&end==s+3&&errno==77);
    s="0x";CHECK(strtol(s,&end,0)==0&&end==s+1&&errno==77);
    s="10102";CHECK(strtoll(s,&end,2)==10&&end==s+4&&errno==77);
    s="zZ!";CHECK(strtoull(s,&end,36)==1295&&end==s+2&&errno==77);
    s="9223372036854775807!";CHECK(strtol(s,&end,10)==LONG_MAX&&end==s+19&&errno==77);
    s="-9223372036854775808!";CHECK(strtoll(s,&end,10)==LLONG_MIN&&end==s+20&&errno==77);
    s="18446744073709551615!";CHECK(strtoull(s,&end,10)==ULLONG_MAX&&end==s+20&&errno==77);
    CHECK(strtoul("-1",0,10)==ULONG_MAX&&errno==77);
    s="999999999999999999999999!";errno=0;CHECK(strtol(s,&end,10)==LONG_MAX&&errno==ERANGE&&*end=='!');
    errno=0;CHECK(strtoll("-999999999999999999999999",0,10)==LLONG_MIN&&errno==ERANGE);
    errno=0;CHECK(strtoull(s,&end,10)==ULLONG_MAX&&errno==ERANGE&&*end=='!');
    const char* empty[]={""," \t+","not numeric","  -x"};
    for(unsigned i=0;i<4;++i){s=empty[i];errno=77;CHECK(strtol(s,&end,10)==0&&end==s&&errno==77);CHECK(strtoull(s,&end,10)==0&&end==s&&errno==77);CHECK(strtod(s,&end)==0&&end==s&&errno==77);}
    for(int base=-1;base<=37;++base)if(base<0||base==1||base>36){s="17";errno=0;end=0;CHECK(strtoll(s,&end,base)==0&&end==s&&errno==EINVAL);}
    errno=77;CHECK(strtol_l("42",0,10,(locale_t)0)==42&&strtoll_l("-42",0,10,(locale_t)0)==-42&&strtoul_l("42",0,10,(locale_t)0)==42&&strtoull_l("42",0,10,(locale_t)0)==42&&errno==77);
    CHECK(imported_strtol_l("42",0,10,(locale_t)0)==42&&imported_strtoll_l("-42",0,10,(locale_t)0)==-42&&imported_strtoul_l("42",0,10,(locale_t)0)==42&&imported_strtoull_l("42",0,10,(locale_t)0)==42&&errno==77);
    s=" -1.25e2suffix";CHECK(strtod(s,&end)==-125.0&&end==s+8&&errno==77);
    s="0x1.8p+2!";CHECK(strtod(s,&end)==6.0&&*end=='!'&&errno==77);
    s="1e+oops";CHECK(strtod(s,&end)==1.0&&end==s+1&&errno==77);
    CHECK(strtof("0.125",0)==0.125f&&errno==77);
    union {double d;uint64_t bits;} negative={strtod("-0",0)};CHECK(negative.bits==0x8000000000000000ULL);
    double inf=strtod("-infinity!",&end);CHECK(inf < -DBL_MAX&&*end=='!');
    double nan=strtod("nan",&end);CHECK(nan!=nan&&!*end);
    errno=0;CHECK(strtod("1e9999",0)>DBL_MAX&&errno==ERANGE);
    errno=0;CHECK(strtod("1e-9999",0)==0&&errno==ERANGE);
    errno=0;CHECK(strtof("1e9999",0)>FLT_MAX&&errno==ERANGE);
    errno=0;CHECK(strtof("1e-9999",0)==0&&errno==ERANGE);
    // Independent base encoder checks all supported radices without printf.
    uint64_t random=0x6d9a7b4c3e2f1085ULL;
    for(int base=2;base<=36;++base)for(int round=0;round<40;++round){
        random=random*6364136223846793005ULL+1442695040888963407ULL;
        uint64_t remaining=random;char reversed[65],encoded[66];unsigned used=0;
        do{unsigned digit=(unsigned)(remaining%(unsigned)base);reversed[used++]=(char)(digit<10?'0'+digit:'a'+digit-10);remaining/=(unsigned)base;}while(remaining);
        for(unsigned i=0;i<used;++i)encoded[i]=reversed[used-i-1];encoded[used]='!';encoded[used+1]=0;
        errno=77;CHECK(strtoull(encoded,&end,base)==random&&end==encoded+used&&errno==77);
        CHECK(strtoul(encoded,&end,base)==random&&end==encoded+used&&errno==77);
        errno=77;long long signed_value=strtoll(encoded,&end,base);
        CHECK(end==encoded+used);
        CHECK(random>(uint64_t)LLONG_MAX?(signed_value==LLONG_MAX&&errno==ERANGE):(signed_value==(long long)random&&errno==77));
        char negative_text[67];negative_text[0]='-';memcpy(negative_text+1,encoded,used+2);
        errno=77;CHECK(strtoull(negative_text,&end,base)==(uint64_t)(0-random)&&end==negative_text+used+1&&errno==77);
        errno=77;signed_value=strtoll(negative_text,&end,base);
        CHECK(end==negative_text+used+1);
        CHECK(random>((uint64_t)LLONG_MAX+1)?(signed_value==LLONG_MIN&&errno==ERANGE):
              (signed_value==(random==((uint64_t)LLONG_MAX+1)?LLONG_MIN:-(long long)random)&&errno==77));
    }
    return 0;
}

extern int cordial_probe_quad_oom(int) __attribute__((weak));
extern long double imported_strtold_l(const char*,char**,locale_t) __asm__("strtold_l");
_Static_assert(LDBL_MANT_DIG==113&&sizeof(long double)==16,"NDK binary128 ABI");
static unsigned quad_mxcsr(void){unsigned x;__asm__ volatile("stmxcsr %0":"=m"(x));return x;}
static void quad_mode(unsigned mode){
    unsigned mx=quad_mxcsr();mx=(mx&~0x603fu)|(mode<<13);__asm__ volatile("ldmxcsr %0"::"m"(mx));
    unsigned short cw;__asm__ volatile("fnstcw %0":"=m"(cw));cw=(cw&~0xc00u)|(mode<<10);__asm__ volatile("fldcw %0"::"m"(cw));
}
extern void cordial_probe_quad_failure(uint64_t,uint64_t,int,int,unsigned) __attribute__((weak));
static int quad_case(const char* s,uint64_t low,uint64_t high,int offset,int error){
    char* end=0;errno=77;long double value=imported_strtold_l(s,&end,0);uint64_t bits[2];memcpy(bits,&value,16);
    int ok=bits[0]==low&&bits[1]==high&&end==s+offset&&errno==(error?error:77);
    if(!ok&&cordial_probe_quad_failure)cordial_probe_quad_failure(bits[0],bits[1],end?(int)(end-s):-1,errno,quad_mxcsr());return ok;
}
static void* quad_worker(void* argument){
    for(int i=0;i<128;++i)if(!quad_case("1267650600228229401496703205377!",4096,0x4063000000000000ULL,31,0))return (void*)1;
    return 0;
}
#include "quad_parse_vectors.inc"
int cordial_binary128_parse_test(void){
    unsigned original_mx=quad_mxcsr();unsigned short original_cw;__asm__ volatile("fnstcw %0":"=m"(original_cw));quad_mode(0);
    CHECK(quad_case("1",0,0x3fff000000000000ULL,1,0));
    CHECK(quad_case(" -0!",0,0x8000000000000000ULL,3,0));
    CHECK(quad_case("x",0,0,0,0));CHECK(quad_case("  +",0,0,0,0));
    CHECK(quad_case("0x1.0000000000000000000000000001p0",1,0x3fff000000000000ULL,34,0));
    CHECK(quad_case("1267650600228229401496703205377!",4096,0x4063000000000000ULL,31,0));
    CHECK(quad_case("0x1p-16494",1,0,10,0));
    CHECK(quad_case("0x1p-16382",0,0x0001000000000000ULL,10,0));
    CHECK(quad_case("Infinity!",0,0x7fff000000000000ULL,8,0));
    CHECK(quad_case("-inf!",0,0xffff000000000000ULL,4,0));
    CHECK(quad_case("1e99999",0,0x7fff000000000000ULL,7,ERANGE));
    CHECK(quad_case("1e-99999",0,0,8,ERANGE));
    CHECK(quad_case("1e+z",0,0x3fff000000000000ULL,1,0));
    CHECK(quad_case("1,5",0,0x3fff000000000000ULL,1,0));
    locale_t c=newlocale(LC_ALL_MASK,"C",0),u=newlocale(LC_ALL_MASK,"C.UTF-8",0);CHECK(c&&u);
    long double cv=imported_strtold_l("1",0,c),uv=imported_strtold_l("1",0,u);uint64_t cb[2],ub[2];memcpy(cb,&cv,16);memcpy(ub,&uv,16);
    CHECK(!memcmp(cb,ub,16)&&cb[0]==0&&cb[1]==0x3fff000000000000ULL);freelocale(c);freelocale(u);
    const char* half="0x1.00000000000000000000000000008p0";
    for(unsigned mode=0;mode<4;++mode){quad_mode(mode);unsigned preset=quad_mxcsr()|0x8041u;__asm__ volatile("ldmxcsr %0"::"m"(preset));unsigned controls=quad_mxcsr()&~63u;
        CHECK(quad_case(half,mode==2?1:0,0x3fff000000000000ULL,35,0));
        CHECK((quad_mxcsr()&~63u)==controls);CHECK((quad_mxcsr()&33u)==33u);
        CHECK(quad_case("-0x1p-16495",mode==1?1:0,0x8000000000000000ULL,11,ERANGE));
    }
    for(unsigned i=0;i<sizeof(quad_vectors)/sizeof(*quad_vectors);++i){
        const struct QuadVector* v=&quad_vectors[i];quad_mode(v->mode);char* stop;
        long double parsed=imported_strtold_l(v->text,&stop,0);uint64_t raw[2];memcpy(raw,&parsed,16);
        if(raw[0]!=v->low||raw[1]!=v->high||*stop)return 1000+i;
    }
    quad_mode(0);char* end;const char* nan="nan(payload)!";long double value=imported_strtold_l(nan,&end,0);uint64_t bits[2];memcpy(bits,&value,16);
    CHECK((bits[1]&0x7fff000000000000ULL)==0x7fff000000000000ULL&&(bits[0]||(bits[1]&0xffffffffffffULL)));
    pthread_t threads[4];for(int i=0;i<4;++i)CHECK(!pthread_create(&threads[i],0,quad_worker,0));
    for(int i=0;i<4;++i){void* result;CHECK(!pthread_join(threads[i],&result)&&!result);}
    char enormous[10016];memcpy(enormous,"0x1.",4);memset(enormous+4,'f',10000);memcpy(enormous+10004,"p0",3);
    CHECK(cordial_probe_quad_oom&&!cordial_probe_quad_oom(1));errno=77;end=0;
    value=imported_strtold_l(enormous,&end,0);int parse_errno=errno;int failures=cordial_probe_quad_oom(0);
    CHECK(parse_errno==ENOMEM&&failures==1&&end==enormous);
    CHECK(quad_case("1",0,0x3fff000000000000ULL,1,0));
    __asm__ volatile("ldmxcsr %0"::"m"(original_mx));__asm__ volatile("fldcw %0"::"m"(original_cw));return 0;
}

extern long double imported_fmal(long double,long double,long double) __asm__("fmal");
#include "quad_fma_vectors.inc"
static int fma_bits(const uint64_t* words,uint64_t low,uint64_t high){
    long double a,b,c;memcpy(&a,words,16);memcpy(&b,words+2,16);memcpy(&c,words+4,16);
    long double value=imported_fmal(a,b,c);uint64_t bits[2];memcpy(bits,&value,16);return bits[0]==low&&bits[1]==high;
}
static void* fma_worker(void* argument){
    unsigned mode=(uintptr_t)argument;quad_mode(mode);const uint64_t cancellation[]={0,0x3fff000000000000ULL,0,0x3fff000000000000ULL,0,0xbfff000000000000ULL};
    for(int i=0;i<128;++i){errno=77;if(!fma_bits(cancellation,0,mode==1?0x8000000000000000ULL:0)||errno!=77)return (void*)1;}return 0;
}
int cordial_binary128_fma_test(void){
    unsigned original=quad_mxcsr();unsigned short cw;__asm__ volatile("fnstcw %0":"=m"(cw));quad_mode(0);
    const uint64_t fusion[]={1,0x3fff000000000000ULL,0xfffffffffffffffeULL,0x3ffeffffffffffffULL,0,0xbfff000000000000ULL};
    errno=77;CHECK(fma_bits(fusion,0,0xbf1f000000000000ULL)&&errno==77&&!(quad_mxcsr()&63));
    const uint64_t invalid[]={0,0,0,0x7fff000000000000ULL,0,0x3fff000000000000ULL};
    long double a,b,c;memcpy(&a,invalid,16);memcpy(&b,invalid+2,16);memcpy(&c,invalid+4,16);long double v=imported_fmal(a,b,c);uint64_t raw[2];memcpy(raw,&v,16);
    CHECK((raw[1]&0x7fff800000000000ULL)==0x7fff800000000000ULL&&(quad_mxcsr()&1));
    for(unsigned i=0;i<sizeof(fma_vectors)/sizeof(*fma_vectors);++i){
        const struct FmaVector* vector=&fma_vectors[i];quad_mode(vector->mode);unsigned preset=quad_mxcsr()|0x8041u;__asm__ volatile("ldmxcsr %0"::"m"(preset));errno=77;
        if(!fma_bits(vector->words,vector->words[6],vector->words[7]))return 2000+i;
        CHECK(errno==77&&(quad_mxcsr()&~63u)==(preset&~63u));
        if((quad_mxcsr()&63u)!=(vector->flags|1u))return 3000+i;
    }
    pthread_t workers[4];for(unsigned i=0;i<4;++i)CHECK(!pthread_create(&workers[i],0,fma_worker,(void*)(uintptr_t)i));
    for(unsigned i=0;i<4;++i){void* result;CHECK(!pthread_join(workers[i],&result)&&!result);}
    __asm__ volatile("ldmxcsr %0"::"m"(original));__asm__ volatile("fldcw %0"::"m"(cw));return 0;
}

extern long double imported_powl(long double,long double) __asm__("powl");
#include "quad_pow_vectors.inc"
static uint64_t pow_max_ulp;
unsigned long long cordial_pow_max_ulp(void){return pow_max_ulp;}
static int pow_bits(const uint64_t* words,uint64_t low,uint64_t high){
    long double a,b;memcpy(&a,words,16);memcpy(&b,words+2,16);long double value=imported_powl(a,b);uint64_t raw[2];memcpy(raw,&value,16);
    return raw[0]==low&&raw[1]==high;
}
static void* pow_worker(void* argument){
    quad_mode((uintptr_t)argument);const uint64_t cube[]={0,0x4000000000000000ULL,0,0x4000800000000000ULL};
    const uint64_t fusion[]={1,0x3fff000000000000ULL,0xfffffffffffffffeULL,0x3ffeffffffffffffULL,0,0xbfff000000000000ULL};
    for(int i=0;i<128;++i){errno=77;if(!pow_bits(cube,0,0x4002000000000000ULL)||!fma_bits(fusion,0,0xbf1f000000000000ULL)||errno!=77)return (void*)1;}return 0;
}
int cordial_binary128_pow_test(void){
    unsigned original=quad_mxcsr();unsigned short cw;__asm__ volatile("fnstcw %0":"=m"(cw));quad_mode(0);pow_max_ulp=0;
    const uint64_t cube[]={0,0x4000000000000000ULL,0,0x4000800000000000ULL};
    CHECK(pow_bits(cube,0,0x4002000000000000ULL));
    const uint64_t negcube[]={0,0xc000000000000000ULL,0,0x4000800000000000ULL};CHECK(pow_bits(negcube,0,0xc002000000000000ULL));
    const uint64_t zero[]={0,0x8000000000000000ULL,0,0xc000800000000000ULL};quad_mode(0);CHECK(pow_bits(zero,0,0xffff000000000000ULL)&&(quad_mxcsr()&4));
    const uint64_t root[]={0,0x4001000000000000ULL,0,0x3ffe000000000000ULL};CHECK(pow_bits(root,0,0x4000000000000000ULL));
    const uint64_t bad[]={0,0xbfff000000000000ULL,0,0x3ffe000000000000ULL};long double x,y;memcpy(&x,bad,16);memcpy(&y,bad+2,16);quad_mode(0);long double z=imported_powl(x,y);uint64_t bits[2];memcpy(bits,&z,16);CHECK((bits[1]&0x7fff800000000000ULL)==0x7fff800000000000ULL&&(quad_mxcsr()&1));
    for(unsigned i=0;i<sizeof(pow_vectors)/sizeof(*pow_vectors);++i){
        const struct PowVector* v=&pow_vectors[i];quad_mode(v->mode);unsigned preset=quad_mxcsr()|0x8041u;__asm__ volatile("ldmxcsr %0"::"m"(preset));
        memcpy(&x,v->words,16);memcpy(&y,v->words+2,16);errno=77;z=imported_powl(x,y);uint64_t raw[2];memcpy(raw,&z,16);
        unsigned __int128 actual=((unsigned __int128)raw[1]<<64)|raw[0],expected=((unsigned __int128)v->words[5]<<64)|v->words[4];
        unsigned __int128 delta=actual>expected?actual-expected:expected-actual;
        if((v->words[5]&0x7fff000000000000ULL)==0x7fff000000000000ULL&&delta)return 6000+i;
        if(delta>4)return 4000+i;if(delta>pow_max_ulp)pow_max_ulp=(uint64_t)delta;
        CHECK(errno==77&&(quad_mxcsr()&~63u)==(preset&~63u)&&(quad_mxcsr()&1));
    }
    quad_mode(0);x=imported_strtold_l("2",0,0);y=imported_strtold_l("-16494",0,0);z=imported_powl(x,y);memcpy(bits,&z,16);CHECK(bits[0]==1&&bits[1]==0);
    pthread_t workers[4];for(unsigned i=0;i<4;++i)CHECK(!pthread_create(&workers[i],0,pow_worker,(void*)(uintptr_t)i));
    for(unsigned i=0;i<4;++i){void* result;CHECK(!pthread_join(workers[i],&result)&&!result);}
    __asm__ volatile("ldmxcsr %0"::"m"(original));__asm__ volatile("fldcw %0"::"m"(cw));return 0;
}
