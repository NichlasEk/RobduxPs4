#include "ps4gl/ps4gl-buffer-memory.h"
#include <stdio.h>
#include <stdint.h>
#include <errno.h>
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL buffer memory line=%d\n",__LINE__);return 1;}}while(0)
int main(void){
#ifdef __ORBIS__
    FILE *out=fopen("/data/cordial-buffer-memory.log","w");
#else
    FILE *out=stdout;
#endif
    if(!out)return 2;
    setvbuf(out,NULL,_IONBF,0);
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
    fprintf(out,"PASS graphics buffer direct backing 512MiB/readback/overflow/two release cycles\n");
    if(out!=stdout)fclose(out);return 0;
}
