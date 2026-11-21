/* Opt-in private, bounded direct-mapped cache. Exact inputs are compared even
 * on hash collision. Corrupt/truncated entries are misses, never successes. */
#include <fcntl.h>
#include <unistd.h>
#ifndef PS4GL_CACHE_ROOT
#define PS4GL_CACHE_ROOT "/data"
#endif
#ifndef PS4GL_COMPILER_ID
#define PS4GL_COMPILER_ID "standalone-cache-test"
#endif
static const char cache_build[] = "complete-spv-v3 " PS4GL_COMPILER_ID;
static uint64_t cache_hits,cache_misses,cache_writes,cache_write_errors;
#define CACHE_COUNT(counter) __atomic_fetch_add(&(counter),1,__ATOMIC_RELAXED)
static unsigned long long cache_hash(const void *p,size_t n){
 const unsigned char*b=p;unsigned long long h=14695981039346656037ull;
 while(n--){h^=*b++;h*=1099511628211ull;}return h;
}
static int cache_path(char *path,size_t cap,const char*source,int stage){
 char marker[256];snprintf(marker,sizeof(marker),"%s/cordial-shader-cache-enabled",PS4GL_CACHE_ROOT);
 int fd=open(marker,O_RDONLY);if(fd<0)return 0;close(fd);
 size_t n=strlen(source);if(n>65536)return 0;
 snprintf(path,cap,"%s/cordial-shader-cache/%04llx-%d.bin",PS4GL_CACHE_ROOT,cache_hash(source,n)%2048,stage);return 1;
}
static int cache_read_entry(const char*source,int stage,uint32_t**words,size_t*bytes,char*log,size_t cap){
 char path[128],build[sizeof(cache_build)];if(!cache_path(path,sizeof(path),source,stage))return 0;
 FILE*f=fopen(path,"rb");if(!f)return 0;
 uint32_t sizes[3];unsigned long long digest;char*input=NULL,*message=NULL;uint32_t*out=NULL;int ok=0;
 if(fread(build,1,sizeof(build),f)!=sizeof(build)||memcmp(build,cache_build,sizeof(build))||
    fread(sizes,sizeof(sizes),1,f)!=1||sizes[0]!=strlen(source)||sizes[1]<20||sizes[1]>1048576||sizes[1]%4||sizes[2]>4096||
    fread(&digest,sizeof(digest),1,f)!=1)goto done;
 input=malloc(sizes[0]);message=calloc(sizes[2]+1,1);out=malloc(sizes[1]);
 if(!input||!message||!out||fread(input,1,sizes[0],f)!=sizes[0]||memcmp(input,source,sizes[0])||
    fread(message,1,sizes[2],f)!=sizes[2]||fread(out,1,sizes[1],f)!=sizes[1]||fgetc(f)!=EOF||ferror(f)||
    out[0]!=0x07230203||cache_hash(out,sizes[1])!=digest)goto done;
 *words=out;out=NULL;*bytes=sizes[1];diagnostic(log,cap,message);ok=1;
done:free(input);free(message);free(out);fclose(f);return ok;
}
static int cache_read(const char*source,int stage,uint32_t**words,size_t*bytes,char*log,size_t cap){
 int ok=cache_read_entry(source,stage,words,bytes,log,cap);
 if(ok)CACHE_COUNT(cache_hits);else CACHE_COUNT(cache_misses);return ok;
}
static void cache_write(const char*source,int stage,const uint32_t*words,size_t bytes,const char*log){
 char path[128],tmp[144];if(!cache_path(path,sizeof(path),source,stage)||bytes>1048576)return;
 snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);if(fd<0){CACHE_COUNT(cache_write_errors);return;}
 FILE*f=fdopen(fd,"wb");if(!f){close(fd);CACHE_COUNT(cache_write_errors);return;}
 uint32_t sizes[]={strlen(source),bytes,log?strlen(log):0};unsigned long long digest=cache_hash(words,bytes);
 int ok=sizes[2]<=4096&&fwrite(cache_build,1,sizeof(cache_build),f)==sizeof(cache_build)&&
 fwrite(sizes,sizeof(sizes),1,f)==1&&fwrite(&digest,sizeof(digest),1,f)==1&&
 fwrite(source,1,sizes[0],f)==sizes[0]&&(!sizes[2]||fwrite(log,1,sizes[2],f)==sizes[2])&&fwrite(words,1,bytes,f)==bytes;
 if(fclose(f))ok=0;
 if(ok && rename(tmp,path)==0)CACHE_COUNT(cache_writes);
 else {CACHE_COUNT(cache_write_errors);unlink(tmp);}
}
