#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
static char root[]="/tmp/cordial-cache-test-XXXXXX";
#define PS4GL_CACHE_ROOT root
static void diagnostic(char*p,size_t n,const char*s){if(p&&n)snprintf(p,n,"%s",s);}
#include "ps4gl/ps4gl-compile-cache.h"
int main(void){
 assert(mkdtemp(root));char path[128],dir[128],marker[128];
 snprintf(dir,sizeof(dir),"%s/cordial-shader-cache",root);assert(!mkdir(dir,0700));
 snprintf(marker,sizeof(marker),"%s/cordial-shader-cache-enabled",root);
 const char*source="void main() {}";uint32_t words[]={0x07230203,0x10000,0,1,0};
 uint32_t*out=NULL;size_t bytes=0;char log[80];
 assert(!cache_read(source,0,&out,&bytes,log,sizeof(log)));
 FILE*f=fopen(marker,"w");assert(f);fclose(f);
 cache_write(source,0,words,sizeof(words),"warning retained");
 assert(cache_read(source,0,&out,&bytes,log,sizeof(log))&&bytes==sizeof(words)&&!memcmp(out,words,bytes)&&!strcmp(log,"warning retained"));free(out);out=NULL;
 assert(!cache_read(source,1,&out,&bytes,log,sizeof(log)));
 /* A direct-map collision must compare the source, never accept the hash alone. */
 char collision[32];strcpy(collision,source);unsigned found=0;
 for(unsigned candidate=0;candidate<65536;++candidate){
  for(unsigned i=0;i<4;++i)collision[i]="0123456789abcdef"[(candidate>>(i*4))&15];
  if(cache_hash(collision,strlen(collision))%2048==cache_hash(source,strlen(source))%2048){found=1;break;}
 }
 assert(found && strcmp(collision,source));
 assert(!cache_read(collision,0,&out,&bytes,log,sizeof(log)));
 assert(cache_path(path,sizeof(path),source,0));
 f=fopen(path,"r+b");assert(f);assert(!fseek(f,-1,SEEK_END));fputc(1,f);fclose(f);
 assert(!cache_read(source,0,&out,&bytes,log,sizeof(log)));
 cache_write(source,0,words,sizeof(words),"");assert(!truncate(path,4));
 assert(!cache_read(source,0,&out,&bytes,log,sizeof(log)));
 cache_write(source,0,words,sizeof(words),"");f=fopen(path,"r+b");assert(f);fputc('X',f);fclose(f);
 assert(!cache_read(source,0,&out,&bytes,log,sizeof(log)));
 unlink(path);unlink(marker);
 /* Package-enabled disk-only cache survives a stop/start without RAM entries,
  * with no dependency on the legacy enable marker. */
 assert(ps4glGLSLSetDiskCache(1));
 cache_write(source,2,words,sizeof(words),"disk-only");
 assert(session_cache_bytes==0);
 assert(cache_path(path,sizeof(path),source,2));
 assert(ps4glGLSLSetDiskCache(0));
 assert(!cache_read(source,2,&out,&bytes,log,sizeof(log)));
 assert(ps4glGLSLSetDiskCache(1));
 assert(cache_read(source,2,&out,&bytes,log,sizeof(log))&&bytes==sizeof(words)&&!memcmp(out,words,bytes));free(out);out=NULL;
 assert(session_cache_bytes==0);
 f=fopen(path,"r+b");assert(f);assert(!fseek(f,-1,SEEK_END));fputc(1,f);fclose(f);
 assert(!cache_read(source,2,&out,&bytes,log,sizeof(log)));
 unlink(path);assert(ps4glGLSLSetDiskCache(0));
 snprintf(path,sizeof(path),"%s/cordial-shader-cache-v4",root);assert(!rmdir(path));
 ps4glGLSLSetSessionCache(1);
 session_write(source,2,words,sizeof(words),"memory");
 assert(session_read(source,2,&out,&bytes,log,sizeof(log)));free(out);out=NULL;
 SessionShader* bucket=session_bucket(cache_hash(source,strlen(source)),2);
 for(unsigned i=0;i<SESSION_WAYS;++i)if(bucket[i].key)bucket[i].key[bucket[i].source_size+bucket[i].log_size+1]^=1;
 assert(!session_read(source,2,&out,&bytes,log,sizeof(log)));
 ps4glGLSLSetSessionCache(0);assert(session_cache_bytes==0);
 rmdir(dir);rmdir(root);puts("PASS compile cache: roundtrip, collision, stage, corruption, truncation, build mismatch");
}
