#include <wchar.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <string.h>
#include <pthread.h>
#include <stdlib.h>
#include <wctype.h>
#include <locale.h>
_Static_assert(sizeof(wchar_t)==4&&WCHAR_MIN==INT_MIN,"Android wchar_t");
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_wide_memory_test(void){
    wchar_t text[]={0x41,0x20ac,0x1f642,-1,INT_MIN,0,INT_MAX,0x41};
    errno=77;CHECK(wcslen(text)==5&&wcslen(text+5)==0);
    CHECK(wmemchr(text,0x41,8)==text&&wmemchr(text,0x1f642,8)==text+2);
    CHECK(wmemchr(text,0,8)==text+5&&wmemchr(text,INT_MAX,8)==text+6);
    CHECK(wmemchr(text+6,0x41,2)==text+7&&!wmemchr(text,0x42,8)&&!wmemchr(text,0x41,0));
    wchar_t limits[]={INT_MIN,-1,0,1,0x1f642,INT_MAX};
    for(int i=0;i<6;++i)for(int j=0;j<6;++j){int r=wmemcmp(limits+i,limits+j,1);CHECK((r>0)-(r<0)==(i>j)-(i<j));}
    CHECK(!wmemcmp(text,text+1,0)&&!wmemcmp(text,text,8));
    struct {uint64_t before;wchar_t data[32];uint64_t after;} b;
    b.before=0x12345678;b.after=0x87654321;
    CHECK(wmemset(b.data,0x12345678,32)==b.data);
    CHECK(wmemcpy(b.data+2,text,8)==b.data+2);
    for(int i=0;i<32;++i)CHECK(b.data[i]==(i>=2&&i<10?text[i-2]:0x12345678));
    wchar_t snapshot[32];for(int i=0;i<32;++i)snapshot[i]=b.data[i];
    CHECK(wmemmove(b.data+4,b.data+2,8)==b.data+4);
    for(int i=0;i<32;++i)CHECK(b.data[i]==(i>=4&&i<12?snapshot[i-2]:snapshot[i]));
    for(int i=0;i<32;++i)snapshot[i]=b.data[i];
    CHECK(wmemmove(b.data+1,b.data+4,8)==b.data+1);
    for(int i=0;i<32;++i)CHECK(b.data[i]==(i>=1&&i<9?snapshot[i+3]:snapshot[i]));
    CHECK(wmemset(b.data,0,0)==b.data&&wmemcpy(b.data,text,0)==b.data&&wmemmove(b.data,text,0)==b.data);
    CHECK(b.before==0x12345678&&b.after==0x87654321&&errno==77);return 0;
}

_Static_assert(sizeof(mbstate_t)==8&&_Alignof(mbstate_t)==1,"NDK conversion-state ABI");
static int scalar_test(uint32_t value){
    mbstate_t state={0};struct {char before;char bytes[4];char after;} encoded={12,{0},34};
    errno=77;size_t n=wcrtomb(encoded.bytes,(wchar_t)value,&state);
    if(n<1||n>4||encoded.before!=12||encoded.after!=34||errno!=77)return 1;
    size_t expected=value<0x80?1:value<0x800?2:value<0x10000?3:4;if(n!=expected)return 2;
    wchar_t decoded=-1;size_t count=mbrtowc(&decoded,encoded.bytes,n,&state);
    return decoded==(wchar_t)value&&count==(value?n:0)&&mbsinit(&state)&&errno==77?0:3;
}
static void* conversion_worker(void* data){
    uint32_t id=(uintptr_t)data;
    for(uint32_t i=0;i<512;++i){uint32_t v=0x10000+id*512+i;if(scalar_test(v))return (void*)1;}
    return 0;
}
int cordial_utf8_test(void){
    static const struct {wchar_t wc;const char* bytes;size_t n;} cases[]={
        {0,"",1},{0x7f,"\x7f",1},{0x80,"\xc2\x80",2},{0x7ff,"\xdf\xbf",2},
        {0x800,"\xe0\xa0\x80",3},{0x20ac,"\xe2\x82\xac",3},{0xd7ff,"\xed\x9f\xbf",3},
        {0xe000,"\xee\x80\x80",3},{0xffff,"\xef\xbf\xbf",3},{0x10000,"\xf0\x90\x80\x80",4},
        {0x1f642,"\xf0\x9f\x99\x82",4},{0x10ffff,"\xf4\x8f\xbf\xbf",4}};
    for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
        struct {char a;mbstate_t state;char b;} box;memset(&box,0xa5,sizeof(box));memset(box.state.__seq,0,4);
        char bytes[6]={12,0,0,0,0,34};errno=77;
        CHECK(wcrtomb(bytes+1,cases[i].wc,&box.state)==cases[i].n);
        CHECK(!memcmp(bytes+1,cases[i].bytes,cases[i].n)&&bytes[0]==12&&bytes[5]==34&&errno==77);
        for(unsigned j=0;j<4;++j)CHECK(box.state.__reserved[j]==0xa5);
        CHECK((unsigned char)box.a==0xa5&&(unsigned char)box.b==0xa5);
        for(size_t split=1;split<cases[i].n;++split){
            mbstate_t state={0};wchar_t result=123;
            CHECK(mbrtowc(&result,cases[i].bytes,split,&state)==(size_t)-2&&!mbsinit(&state)&&result==123);
            CHECK(mbrtowc(&result,cases[i].bytes+split,cases[i].n-split,&state)==cases[i].n-split);
            CHECK(result==cases[i].wc&&mbsinit(&state)&&errno==77);
        }
    }
    for(uint32_t value=0;value<=0x10ffff;++value)if(value<0xd800||value>0xdfff)CHECK(!scalar_test(value));
    const char* bad[]={"\xc0\x80","\xe0\x80\x80","\xed\xa0\x80","\xf4\x90\x80\x80","\xf8","\x80","\xe2!"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);++i){mbstate_t state={0};wchar_t wc=123;errno=77;
        CHECK(mbrtowc(&wc,bad[i],strlen(bad[i]),&state)==(size_t)-1&&errno==EILSEQ&&wc==123&&mbsinit(&state));}
    mbstate_t state={0};wchar_t wc=123;errno=77;
    CHECK(mbrtowc(&wc,"",0,&state)==(size_t)-2&&wc==123&&errno==77);
    CHECK(mbrlen("\xe2",1,&state)==(size_t)-2);CHECK(mbrtowc(0,0,0,&state)==(size_t)-1&&errno==EILSEQ&&mbsinit(&state));
    errno=77;CHECK(mbtowc(&wc,0,0)==0&&errno==77);CHECK(mbtowc(&wc,"\xe2",1)==-1&&errno==EILSEQ);
    for(int c=-1;c<=256;++c){errno=77;CHECK(btowc(c)==(c>=0&&c<128?(wint_t)c:WEOF));CHECK(wctob((wint_t)c)==(c>=0&&c<128?c:EOF));CHECK(errno==77);}
    const char text[]="A\xe2\x82\xac\xf0\x9f\x99\x82";const char* source=text;wchar_t out[5]={11,11,11,11,11};
    CHECK(mbsrtowcs(0,&source,0,&state)==3&&source==text);
    CHECK(mbsrtowcs(out,&source,2,&state)==2&&source==text+4&&out[0]=='A'&&out[1]==0x20ac&&out[2]==11);
    CHECK(mbsrtowcs(out+2,&source,3,&state)==1&&!source&&out[2]==0x1f642&&out[3]==0&&out[4]==11);
    source=text;errno=77;CHECK(mbsnrtowcs(out,&source,3,5,&state)==(size_t)-1&&errno==EILSEQ&&source==text+3&&mbsinit(&state));
    const wchar_t wide[]={0x20ac,0x1f642,0};const wchar_t* from=wide;char dest[9];memset(dest,0x5a,sizeof(dest));
    CHECK(wcsnrtombs(0,&from,3,0,&state)==7&&from==wide);
    CHECK(wcsnrtombs(dest,&from,3,2,&state)==0&&from==wide&&dest[0]==0x5a);
    CHECK(wcsnrtombs(dest,&from,3,3,&state)==3&&from==wide+1&&!memcmp(dest,"\xe2\x82\xac",3)&&dest[3]==0x5a);
    CHECK(wcsrtombs(dest+3,&from,5,&state)==4&&!from&&dest[7]==0&&dest[8]==0x5a);
    // Preserve the vendored encoder's legacy range; decoding remains scalar-only.
    CHECK(wcrtomb(dest,0xd800,&state)==3&&wcrtomb(dest,0x1fffff,&state)==4);
    errno=77;CHECK(wcrtomb(dest,0x200000,&state)==(size_t)-1&&errno==EILSEQ);
    pthread_t threads[4];int count=0,error=0;
    for(;count<4;++count)if(pthread_create(&threads[count],0,conversion_worker,(void*)(uintptr_t)count)){error=1;break;}
    for(int i=0;i<count;++i){void* result=0;if(pthread_join(threads[i],&result)||result)error=2;}CHECK(!error);return 0;
}

int cordial_unicode_test(void){
    locale_t c=newlocale(LC_ALL_MASK,"C",0),u=newlocale(LC_ALL_MASK,"C.UTF-8",0);CHECK(c&&u);
    errno=77;CHECK(iswalpha_l(0x03b1,c)&&iswalpha_l(0x03b1,u));
    CHECK(iswdigit_l(0x0660,c)&&iswspace_l(0x2003,u)&&iswpunct_l(0x2014,c));
    CHECK(towlower_l(0x0410,c)==0x0430&&towupper_l(0x03b1,u)==0x0391);
    int (*functions[])(wint_t,locale_t)={iswalpha_l,iswblank_l,iswcntrl_l,iswdigit_l,iswlower_l,iswprint_l,iswpunct_l,iswspace_l,iswupper_l,iswxdigit_l};
    uint64_t hash=14695981039346656037ULL;
    for(uint32_t cp=0;cp<=0x10ffff;++cp){
        uint32_t bits=0;for(unsigned i=0;i<10;++i)if(functions[i](cp,cp&1?c:u))bits|=1u<<i;
        uint32_t fields[]={bits,towlower_l(cp,c),towupper_l(cp,u)};
        for(unsigned i=0;i<3;++i)for(unsigned shift=0;shift<32;shift+=8){hash^=(fields[i]>>shift)&255;hash*=1099511628211ULL;}
    }
    CHECK(hash==0x74cdd734b8cd1a2fULL&&errno==77);
    uint32_t invalid[]={0x110000,0x80000000,0xffffffff};
    for(unsigned j=0;j<3;++j){for(unsigned i=0;i<10;++i)CHECK(!functions[i](invalid[j],c));CHECK(towlower_l(invalid[j],u)==invalid[j]&&towupper_l(invalid[j],c)==invalid[j]);}
    freelocale(c);freelocale(u);CHECK(errno==77);return 0;
}
