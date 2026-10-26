#include <wchar.h>
#include <stdint.h>
#include <limits.h>
#include <errno.h>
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
