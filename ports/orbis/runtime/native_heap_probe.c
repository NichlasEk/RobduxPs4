#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
size_t cordial_native_heap_backed_bytes(void);
size_t cordial_native_large_heap_bytes(void);
#define CHECK(x) do{if(!(x)){fprintf(out,"FAIL native heap line=%d\n",__LINE__);return 1;}}while(0)
// Each allocation stays below pinned musl's mmap threshold, exercising its bins.
static unsigned char *blocks[8192];
int main(void){
 FILE *out=fopen("/data/cordial-native-heap.log","w");if(!out)return 2;
 setvbuf(out,NULL,_IONBF,0);
 size_t first_peak=0;
 for(unsigned cycle=0;cycle<2;++cycle){
  for(unsigned i=0;i<8192;++i){
   blocks[i]=calloc(1,65536);CHECK(blocks[i]&&!((uintptr_t)blocks[i]&15));
   for(size_t j=0;j<65536;j+=4096){CHECK(blocks[i][j]==0);blocks[i][j]=(unsigned char)(i+j/4096);}
   CHECK(blocks[i][65535]==0);blocks[i][65535]=73;
  }
  size_t peak=cordial_native_heap_backed_bytes();CHECK(peak>=512u*1024u*1024u);
  if(!cycle)first_peak=peak;else CHECK(peak<=first_peak+2u*1024u*1024u);
  for(unsigned i=0;i<8192;++i){
   for(size_t j=0;j<65536;j+=4096)CHECK(blocks[i][j]==(unsigned char)(i+j/4096));
   CHECK(blocks[i][65535]==73);free(blocks[i]);blocks[i]=NULL;
  }
  fprintf(out,"HEAP cycle=%u backing=%zu retained for musl reuse\n",cycle,peak);
 }
 unsigned char *p=malloc(257);CHECK(p);memset(p,91,257);
 unsigned char *q=realloc(p,120000);CHECK(q);for(unsigned i=0;i<257;++i)CHECK(q[i]==91);
 volatile size_t impossible=SIZE_MAX;errno=0;CHECK(!realloc(q,impossible));
 for(unsigned i=0;i<257;++i)CHECK(q[i]==91);
 free(q);
 // Large mmap-backed native chunks must exceed the flexible-pool capacity,
 // preserve calloc/realloc contents, and return all direct backing on free.
 size_t baseline=cordial_native_large_heap_bytes();
 for(unsigned cycle=0;cycle<2;++cycle){
  for(unsigned i=0;i<64;++i){
   blocks[i]=calloc(1,8u*1024u*1024u);CHECK(blocks[i]);
   for(size_t j=0;j<8u*1024u*1024u;j+=4096){CHECK(blocks[i][j]==0);blocks[i][j]=(unsigned char)(i+17);}
  }
  CHECK(cordial_native_large_heap_bytes()>=baseline+512u*1024u*1024u);
  unsigned char* moved=realloc(blocks[0],12u*1024u*1024u);CHECK(moved);blocks[0]=moved;
  for(size_t j=0;j<8u*1024u*1024u;j+=4096)CHECK(moved[j]==17);
  moved=realloc(blocks[0],1024);CHECK(moved);blocks[0]=moved;CHECK(moved[0]==17);
  for(unsigned i=0;i<64;++i)free(blocks[i]);
  CHECK(cordial_native_large_heap_bytes()==baseline);
  fprintf(out,"LARGE HEAP cycle=%u live=%zu reclaimed\n",cycle,cordial_native_large_heap_bytes());
 }
 fprintf(out,"PASS native malloc arena 512MiB/calloc/realloc/reuse\n");fclose(out);return 0;
}
