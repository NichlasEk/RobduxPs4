#define _GNU_SOURCE
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
_Static_assert(sizeof(va_list)==24&&sizeof(long double)==16&&__LDBL_MANT_DIG__==113,"Android x86-64 varargs/binary128");
extern int __vsnprintf_chk(char*,size_t,int,size_t,const char*,va_list);
extern int __vsprintf_chk(char*,int,size_t,const char*,va_list);
extern int __snprintf_chk(char*,size_t,int,size_t,const char*,...);
extern int __sprintf_chk(char*,int,size_t,const char*,...);
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static int reusable(char* output,size_t capacity,const char* format,...){
    char again[512];va_list a;va_start(a,format);
    int first=vsnprintf(output,capacity,format,a);
    int second=vsnprintf(again,sizeof(again),format,a);va_end(a);
    return first==second&&first>=0&&!strcmp(output,again)?first:-1;
}
static int vf(FILE* file,const char* format,...){va_list a;va_start(a,format);int result=vfprintf(file,format,a);va_end(a);return result;}
static int vp(const char* format,...){va_list a;va_start(a,format);int result=vprintf(format,a);va_end(a);return result;}
static int vs(char* output,const char* format,...){va_list a;va_start(a,format);int result=vsprintf(output,format,a);va_end(a);return result;}
static int va(char** output,const char* format,...){va_list a;va_start(a,format);int result=vasprintf(output,format,a);va_end(a);return result;}
static int checked(char* output,size_t capacity,int sized,const char* format,...){
    va_list a;va_start(a,format);int result=sized?__vsnprintf_chk(output,capacity,0,capacity,format,a):__vsprintf_chk(output,0,capacity,format,a);va_end(a);return result;
}
struct Work {FILE* file;int id;};
static void* writer(void* value){struct Work* w=value;for(int i=0;i<32;++i)if(fprintf(w->file,"T%d:%02d\n",w->id,i)!=6)return (void*)1;return 0;}
int cordial_format_stdout[3];
int cordial_format_test(const char* path,const char* concurrent){
    struct {uint32_t before;char text[512];uint32_t after;} b={0x12345678,{0},0x87654321};
    errno=77;
    const char* mixed="-1 2 -3 4 -5 6 -7 8 -9 10|0.5 1.5 2.5 3.5 4.5 5.5 6.5 7.5 8.5 9.5|tail";
    CHECK(reusable(b.text,sizeof(b.text),"%d %u %ld %lu %lld %llu %jd %zu %td %d|%.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f|%s",-1,2u,-3L,4UL,-5LL,6ULL,(intmax_t)-7,(size_t)8,(ptrdiff_t)-9,10,.5,1.5,2.5,3.5,4.5,5.5,6.5,7.5,8.5,9.5,"tail")==strlen(mixed));
    CHECK(!strcmp(b.text,mixed)&&errno==77);
    CHECK(snprintf(b.text,sizeof(b.text),"%3$*1$.*2$f|%4$ld",8,2,1.25,-7L)==11&&!strcmp(b.text,"    1.25|-7"));
    CHECK(snprintf(b.text,sizeof(b.text),"%9$d%8$d%7$d%6$d%5$d%4$d%3$d%2$d%1$d",1,2,3,4,5,6,7,8,9)==9&&!strcmp(b.text,"987654321"));
    CHECK(snprintf(b.text,sizeof(b.text),"%hhd %hu %.2e %a %.1f",(int)-128,(unsigned)65535,1.25,1.5,-0.0)==strlen("-128 65535 1.25e+00 0x1.8p+0 -0.0"));
    CHECK(!strcmp(b.text,"-128 65535 1.25e+00 0x1.8p+0 -0.0"));
    const char* legacy="%D %U %O %qd";
    CHECK(snprintf(b.text,sizeof(b.text),legacy,-5L,6UL,8UL,-9LL)==10&&!strcmp(b.text,"-5 6 10 -9"));
    CHECK(snprintf(b.text,4,"abcdef")==6&&!strcmp(b.text,"abc"));
    CHECK(snprintf(0,0,"%s %d","count",17)==8);
    b.text[0]='Q';CHECK(snprintf(b.text,0,"ignored")==7&&b.text[0]=='Q');
    CHECK(sprintf(b.text,"%s:%d","räksmörgås",42)==strlen("räksmörgås:42")&&!strcmp(b.text,"räksmörgås:42"));
    CHECK(vs(b.text,"A%cB",0)==3&&!memcmp(b.text,"A\0B\0",4));
    CHECK(checked(b.text,sizeof(b.text),1,"%.2f %d",2.5,17)==7&&!strcmp(b.text,"2.50 17"));
    CHECK(checked(b.text,sizeof(b.text),0,"%s %d","checked",3)==9&&!strcmp(b.text,"checked 3"));
    CHECK(__snprintf_chk(b.text,4,0,sizeof(b.text),"%s","abcdef")==6&&!strcmp(b.text,"abc"));
    CHECK(__sprintf_chk(b.text,0,(size_t)-1,"%s:%u","unknown",5u)==9&&!strcmp(b.text,"unknown:5"));
    char* allocated=0;CHECK(asprintf(&allocated,"allocated %d %.1f",7,2.5)==15&&allocated&&!strcmp(allocated,"allocated 7 2.5"));free(allocated);
    CHECK(va(&allocated,"%08x",0x1234)==8&&!strcmp(allocated,"00001234"));free(allocated);
    strcpy(b.text,"untouched");errno=0;
    CHECK(snprintf(b.text,sizeof(b.text),"prefix %.3Lf suffix",1.25L)==-1&&errno==ENOTSUP&&!strcmp(b.text,"untouched"));
    CHECK(snprintf(b.text,sizeof(b.text),"%ls",L"wide")==-1&&errno==ENOTSUP&&!strcmp(b.text,"untouched"));
    CHECK(snprintf(b.text,sizeof(b.text),"%m")==-1&&errno==ENOTSUP&&!strcmp(b.text,"untouched"));
    CHECK(snprintf(b.text,sizeof(b.text),"%10$d",1,2,3,4,5,6,7,8,9,10)==-1&&errno==ENOTSUP);
    const char* huge="%2147483648d";CHECK(snprintf(b.text,sizeof(b.text),huge,1)==-1&&errno==EOVERFLOW);
    const char* invalid="%Q";CHECK(snprintf(b.text,sizeof(b.text),invalid)==-1&&errno==EINVAL);
    allocated=(char*)1;CHECK(va(&allocated,"%Lf",1.L)==-1&&!allocated&&errno==ENOTSUP);
    CHECK(b.before==0x12345678&&b.after==0x87654321);
    FILE* f=fopen(path,"w+");CHECK(f);
    const char* line="value|-00017|0x123456789abcdef0|7|1.250\n";
    CHECK(fprintf(f,"%s|%+06d|%#llx|%zu|%.3f\n","value",-17,0x123456789abcdef0ULL,(size_t)7,1.25)==strlen(line));
    CHECK(vf(f,"second:%d\n",42)==10&&fflush(f)==0&&fseek(f,0,SEEK_SET)==0);
    size_t n=fread(b.text,1,sizeof(b.text),f);CHECK(n==strlen(line)+10&&!memcmp(b.text,line,strlen(line))&&!memcmp(b.text+strlen(line),"second:42\n",10));
    CHECK(fclose(f)==0);f=fopen(path,"r");CHECK(f);errno=0;
    CHECK(fprintf(f,"rejected %d",1)==-1&&ferror(f)&&errno==EBADF);clearerr(f);CHECK(fclose(f)==0);
#if __ANDROID_API__ >= 23
    f=fopen(path,"a");CHECK(f);FILE* previous=stdout;stdout=f;
    int a=printf("redirect:%d\n",3),c=vp("vredirect:%d\n",4);int closed=fflush(stdout);stdout=previous;
    CHECK(a==11&&c==12&&closed==0&&fclose(f)==0);
#endif
    cordial_format_stdout[0]=printf("FORMAT stdout %d\n",__ANDROID_API__);
    cordial_format_stdout[1]=errno;cordial_format_stdout[2]=ferror(stdout);
    CHECK(cordial_format_stdout[0]==17);
    CHECK(fprintf(stderr,"FORMAT stderr %d\n",__ANDROID_API__)==17);
    f=fopen(concurrent,"w+");CHECK(f);struct Work wa={f,1},wb={f,2};pthread_t ta,tb;void *ra=0,*rb=0;
    CHECK(pthread_create(&ta,0,writer,&wa)==0);
    if(pthread_create(&tb,0,writer,&wb)){pthread_join(ta,0);return __LINE__;}
    CHECK(pthread_join(ta,&ra)==0&&pthread_join(tb,&rb)==0&&!ra&&!rb&&fflush(f)==0&&fseek(f,0,SEEK_SET)==0);
    unsigned seen[2][32]={{0}};int lines=0;
    while(fgets(b.text,sizeof(b.text),f)){
        CHECK(strlen(b.text)==6&&b.text[0]=='T'&&b.text[2]==':'&&b.text[5]=='\n');
        int id=b.text[1]-'1',index=(b.text[3]-'0')*10+b.text[4]-'0';CHECK(id>=0&&id<2&&index>=0&&index<32);++seen[id][index];++lines;
    }
    CHECK(lines==64&&fclose(f)==0);for(int id=0;id<2;++id)for(int i=0;i<32;++i)CHECK(seen[id][i]==1);
    return 0;
}
void cordial_format_fatal(int which){
    char b[4];int count=0;volatile size_t capacity=sizeof(b);
    if(which==0)snprintf(b,sizeof(b),"%n",&count);
    else if(which==1)__snprintf_chk(b,capacity+1,0,capacity,"%d",7);
    else if(which==2)checked(b,capacity,0,"%s","1234");
}
