#include <stdio.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>
extern size_t __fread_chk(void*,size_t,size_t,FILE*,size_t);
extern size_t __fwrite_chk(const void*,size_t,size_t,FILE*,size_t);
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
static const unsigned char bytes[8]={0,1,2,3,0xfc,0xfd,0xfe,0xff};
int cordial_block_io_test(const char* path){
    FILE* f=fopen(path,"w+");CHECK(f);
    errno=77;CHECK(__fwrite_chk(bytes,2,4,f,sizeof(bytes))==4&&errno==77);
    CHECK(!fflush(f)&&ftell(f)==8&&!ferror(f));
    struct {uint64_t before;unsigned char data[8];uint64_t after;} buffer;
    buffer.before=0x12345678;buffer.after=0x87654321;
    for(int variant=0;variant<4;++variant){
        for(int edge=0;edge<2;++edge){
            size_t size=edge?SIZE_MAX:SIZE_MAX/2+1;
            memset(buffer.data,0xa5,sizeof(buffer.data));errno=0;
            size_t result=variant==0?fread(buffer.data,size,2,f):
                variant==1?fwrite(buffer.data,size,2,f):
                variant==2?__fread_chk(buffer.data,size,2,f,0):
                __fwrite_chk(buffer.data,size,2,f,0);
            CHECK(result==0&&errno==EOVERFLOW&&ferror(f)&&!feof(f)&&ftell(f)==8);
            for(int i=0;i<8;++i)CHECK(buffer.data[i]==0xa5);
            CHECK(buffer.before==0x12345678&&buffer.after==0x87654321);
            clearerr(f);CHECK(!ferror(f));
        }
    }
    errno=88;
    CHECK(!__fread_chk(0,0,SIZE_MAX,f,0)&&!__fwrite_chk(0,SIZE_MAX,0,f,0));
    CHECK(errno==88&&!ferror(f)&&!feof(f)&&ftell(f)==8);
    CHECK(!fseek(f,0,SEEK_SET));
    CHECK(__fread_chk(buffer.data,2,4,f,8)==4&&!memcmp(bytes,buffer.data,8));
    CHECK(!ferror(f)&&!feof(f));
    CHECK(!fseek(f,1,SEEK_SET));memset(buffer.data,0xa5,8);
    CHECK(__fread_chk(buffer.data,2,4,f,8)==3&&feof(f)&&!ferror(f));
    CHECK(!memcmp(buffer.data,bytes+1,7)&&buffer.data[7]==0xa5);
    clearerr(f);CHECK(!fclose(f));
    // Opaque standard stream identity must still be translated on the overflow path.
    errno=0;CHECK(!__fwrite_chk(bytes,SIZE_MAX,2,stdout,0)&&errno==EOVERFLOW&&ferror(stdout));
    clearerr(stdout);CHECK(!ferror(stdout));
    return 0;
}
int cordial_block_io_fatal(const char* path,int variant){
    FILE* f=fopen(path,"w+");if(!f)return 1;
    if(fwrite(bytes,1,8,f)!=8||fseek(f,0,SEEK_SET))return 2;
    unsigned char buffer[8];
    if(variant)__fwrite_chk(bytes,2,4,f,7);else __fread_chk(buffer,2,4,f,7);
    fclose(f);return 3;
}
