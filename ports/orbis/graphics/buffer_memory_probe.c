#include "ps4gl/ps4gl-buffer-memory.h"
#include <stdio.h>
#include <stdint.h>
#include <errno.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL buffer memory line=%d\n",__LINE__);return 1;}}while(0)
int main(void){
#ifdef __ORBIS__
    FILE *out=fopen("/data/cordial-buffer-memory.log","w");
#else
    FILE *out=stdout;
#endif
    if(!out)return 2;
    setvbuf(out,NULL,_IONBF,0);
    size_t capacity=ps4glBufferPageCapacity(65536);
    CHECK(capacity>=65536 && ps4glBufferPageCapacity(capacity)==capacity);
    CHECK(ps4glBufferPageCapacity(capacity+1)==capacity+PS4GL_BUFFER_PAGE_BYTES);
    CHECK(!ps4glBufferPageCapacity(SIZE_MAX));
    unsigned char *rounded=ps4glBufferAlloc(capacity);CHECK(rounded);
    CHECK(ps4glBufferDirectBytes()==capacity+PS4GL_BUFFER_HEADER_BYTES);
    rounded[capacity-1]=23;CHECK(rounded[capacity-1]==23);
    ps4glBufferFree(rounded);CHECK(!ps4glBufferDirectBytes());
    unsigned char *zero=ps4glBufferAllocZero(131071);CHECK(zero);
    for(size_t i=0;i<131071;++i)CHECK(zero[i]==0);
    zero[131070]=23;ps4glBufferFree(zero);CHECK(!ps4glBufferDirectBytes());
    const size_t bytes=256u*1024u*1024u;
    for(int cycle=0;cycle<2;++cycle){
        unsigned char *a=ps4glBufferAlloc(bytes),*b=ps4glBufferAlloc(bytes),*small=ps4glBufferAlloc(127);
        CHECK(a&&b&&small&&!((uintptr_t)a&15)&&!((uintptr_t)small&15));
        CHECK(ps4glBufferDirectBytes()>2*bytes);
        for(size_t i=0;i<bytes;i+=16384){a[i]=(unsigned char)(i/16384);b[i]=(unsigned char)~a[i];}
        a[bytes-1]=73;b[bytes-1]=91;small[126]=17;
        for(size_t i=0;i<bytes;i+=16384)CHECK(a[i]==(unsigned char)(i/16384)&&b[i]==(unsigned char)~a[i]);
        CHECK(a[bytes-1]==73&&b[bytes-1]==91&&small[126]==17);
        errno=0;CHECK(!ps4glBufferAlloc(SIZE_MAX)&&errno==ENOMEM);
        CHECK(a[bytes-1]==73); /* failed allocation preserves existing stores */
        ps4glBufferFree(b);ps4glBufferFree(small);ps4glBufferFree(a);ps4glBufferFree(NULL);
        CHECK(!ps4glBufferDirectBytes());
    }
#ifdef __ORBIS__
    /* Exercise fallback against actual flexible-pool exhaustion, not a stub. */
    void *pressure[1024];size_t count=0;
    while(count<1024 && (pressure[count]=malloc(1024*1024)))++count;
    CHECK(count<1024);
    while(count<1024 && (pressure[count]=malloc(16384)))++count;
    CHECK(count<1024);
    /* Pick a request large enough to exceed allocator fragments, below 64KiB. */
    size_t before=ps4glBufferDirectBytes();
    unsigned char *scratch=ps4glBufferAlloc(65535);
    int valid=scratch!=NULL;
    if(scratch){scratch[0]=19;scratch[65534]=23;valid&=scratch[0]==19&&scratch[65534]==23;}
    int used_direct=ps4glBufferDirectBytes()>before;
    ps4glBufferFree(scratch);
    while(count)free(pressure[--count]);
    CHECK(valid&&used_direct&&ps4glBufferDirectBytes()==before);
    fprintf(out,"PASS small staging fallback with exhausted flexible heap/readback/release\n");
#endif
    fprintf(out,"PASS graphics buffer direct backing 512MiB/readback/overflow/two release cycles\n");
    if(out!=stdout)fclose(out);return 0;
}
