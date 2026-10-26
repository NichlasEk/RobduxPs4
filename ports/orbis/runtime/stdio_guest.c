#include <stdio.h>
#include <stdint.h>
#include <errno.h>
#include <wchar.h>
#include <string.h>
#if __ANDROID_API__ < 23
_Static_assert(sizeof(FILE)==152 && _Alignof(FILE)==8,"NDK legacy FILE stride/alignment");
#endif
int cordial_stdio_identity(void* in,void* out,void* err) {
    return stdin==in && stdout==out && stderr==err;
}
int cordial_stdio_descriptors[3];
int cordial_stdio_error_result[3];
int cordial_stdio_test(const char* path,int descriptor,const char* absent) {
    if(!stdin||!stdout||!stderr||stdin==stdout||stdout==stderr)return 1;
    cordial_stdio_descriptors[0]=fileno(stdin);cordial_stdio_descriptors[1]=fileno(stdout);cordial_stdio_descriptors[2]=fileno(stderr);
    if(cordial_stdio_descriptors[0]!=0||cordial_stdio_descriptors[1]!=1||cordial_stdio_descriptors[2]!=2)return 2;
    errno=0;
    if(fopen(absent,"r")||errno!=ENOENT)return 3;
    FILE* f=fopen(path,"w+");if(!f)return 4;
    if(setvbuf(f,0,_IONBF,0))return 5;
    const unsigned char bytes[]={65,0,66,10};
    if(fwrite(bytes,2,2,f)!=2||ftell(f)!=4||ftello(f)!=4)return 6;
    if(fseeko(f,((off_t)1<<33),SEEK_SET)||ftello(f)!=((off_t)1<<33))return 7;
    if(fseek(f,0,SEEK_SET))return 8;
    struct {uint32_t before;unsigned char data[8];uint32_t after;} buf;
    buf.before=0x12345678;buf.after=0xabcdef01;
    if(fread(buf.data,2,4,f)!=2||!feof(f)||ferror(f))return 9;
    for(int i=0;i<4;++i)if(buf.data[i]!=bytes[i])return 10;
    if(buf.before!=0x12345678||buf.after!=0xabcdef01)return 11;
    clearerr(f);if(feof(f)||ferror(f))return 12;
    if(fseek(f,0,SEEK_SET)||getc(f)!='A'||ungetc('Z',f)!='Z'||fgetc(f)!='Z')return 13;
    if(fseek(f,0,SEEK_SET)||fputs("line",f)<0||fputc('\n',f)!='\n'||fflush(f))return 14;
    if(fseek(f,0,SEEK_SET))return 15;
    char line[8];if(fgets(line,sizeof(line),f)!=line||line[0]!='l'||line[4]!='\n'||line[5]!=0)return 16;
    if(fclose(f))return 17;
    f=fopen(path,"r");if(!f)return 18;
    errno=0;cordial_stdio_error_result[0]=(int)fwrite(bytes,1,1,f);cordial_stdio_error_result[1]=ferror(f);cordial_stdio_error_result[2]=errno;
    if(cordial_stdio_error_result[0]!=0||!cordial_stdio_error_result[1]||cordial_stdio_error_result[2]!=EBADF)return 19;
    clearerr(f);if(ferror(f)||fclose(f))return 20;
    f=fdopen(descriptor,"w");if(!f)return 21;
    if(fputs("descriptor",f)<0||fclose(f))return 22;
    if(fputs("NDK stdio stderr\n",stderr)<0||puts("NDK stdio stdout")<0||fflush(0))return 23;
    errno=0;
    if(fwrite("x",1,1,stdin)!=0||!ferror(stdin)||errno!=EBADF)return 27;
    clearerr(stdin);if(ferror(stdin))return 28;
    if(ungetc('Q',stdin)!='Q'||getc(stdin)!='Q')return 24;
    const unsigned char marker[]={0x41,0,0x5a};
    if(fwrite(marker,1,3,stdout)!=3||fflush(stdout)||ferror(stdout))return 25;
    clearerr(stdout);if(ferror(stdout))return 26;
    return 0;
}

#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
int cordial_wide_stdio_test(const char* path){
    FILE* f=fopen(path,"w+");CHECK(f);CHECK(!setvbuf(f,0,_IONBF,0));errno=77;
    wchar_t values[]={L'A',0x20ac,0x1f642,0,0x10ffff};
    for(unsigned i=0;i<5;++i)CHECK(fputwc(values[i],f)==(wint_t)values[i]&&errno==77);
    CHECK(!fflush(f)&&!fseek(f,0,SEEK_SET));
    const unsigned char expected[]={0x41,0xe2,0x82,0xac,0xf0,0x9f,0x99,0x82,0,0xf4,0x8f,0xbf,0xbf};
    // Verify wide reads first, then reopen for independent byte-level readback.
    for(unsigned i=0;i<5;++i)CHECK(getwc(f)==(wint_t)values[i]&&errno==77);
    CHECK(getwc(f)==WEOF&&feof(f)&&!ferror(f)&&errno==77);
    CHECK(ungetwc(0x1f642,f)==0x1f642&&!feof(f));CHECK(fgetwc(f)==0x1f642&&getwc(f)==WEOF&&feof(f));
    errno=77;CHECK(ungetwc(WEOF,f)==WEOF&&feof(f)&&errno==77);
    CHECK(!fseek(f,0,SEEK_SET));CHECK(ungetwc(0x20ac,f)==0x20ac&&getwc(f)==0x20ac&&getwc(f)=='A');
    CHECK(!fclose(f));
    f=fopen(path,"r");CHECK(f);unsigned char actual[sizeof(expected)];CHECK(fread(actual,1,sizeof(actual),f)==sizeof(actual)&&!memcmp(actual,expected,sizeof(actual)));CHECK(!fclose(f));
    f=fopen(path,"r");CHECK(f);CHECK(!setvbuf(f,0,_IONBF,0));errno=0;CHECK(fputwc(0x20ac,f)==WEOF&&ferror(f)&&errno==EBADF);CHECK(!fclose(f));
    const unsigned char malformed[]={0xe2,0x82};f=fopen(path,"w");CHECK(f);CHECK(fwrite(malformed,1,2,f)==2);CHECK(!fclose(f));
    f=fopen(path,"r");CHECK(f);errno=77;CHECK(getwc(f)==WEOF&&ferror(f)&&errno==EILSEQ);clearerr(f);CHECK(!ferror(f)&&!feof(f));CHECK(!fclose(f));
    f=fopen(path,"w+");CHECK(f);errno=77;CHECK(fputwc((wchar_t)0x200000,f)==WEOF&&ferror(f)&&errno==EILSEQ);clearerr(f);
    errno=77;CHECK(ungetwc(0x200000,f)==WEOF&&errno==EILSEQ&&ftell(f)==0);CHECK(!fclose(f));
    errno=77;CHECK(ungetwc(0x20ac,stdin)==0x20ac&&getwc(stdin)==0x20ac&&errno==77);return 0;
}
