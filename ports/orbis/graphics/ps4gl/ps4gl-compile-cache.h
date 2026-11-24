/* Opt-in private, bounded direct-mapped cache. Exact inputs are compared even
 * on hash collision. Corrupt/truncated entries are misses, never successes. */
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#ifndef PS4GL_CACHE_ROOT
#define PS4GL_CACHE_ROOT "/data"
#endif
#ifndef PS4GL_COMPILER_ID
#define PS4GL_COMPILER_ID "standalone-cache-test"
#endif
static const char cache_build[] = "complete-spv-v3 " PS4GL_COMPILER_ID;
/* Explicit package policy is independent of the legacy /data marker and RAM
 * retention. A new namespace preserves the previous experiment for rollback. */
static int disk_cache_enabled;
int ps4glGLSLSetDiskCache(int enabled){
 disk_cache_enabled=0;
 if(!enabled)return 1;
 char directory[256];snprintf(directory,sizeof(directory),"%s/cordial-shader-cache-v4",PS4GL_CACHE_ROOT);
 if(mkdir(directory,0700)&&errno!=EEXIST)return 0;
 struct stat st;
 if(stat(directory,&st)||!S_ISDIR(st.st_mode))return 0;
 disk_cache_enabled=1;return 1;
}
static uint64_t cache_hits,cache_misses,cache_writes,cache_write_errors;
#define CACHE_COUNT(counter) __atomic_fetch_add(&(counter),1,__ATOMIC_RELAXED)
static unsigned long long cache_hash(const void *p,size_t n){
 const unsigned char*b=p;unsigned long long h=14695981039346656037ull;
 while(n--){h^=*b++;h*=1099511628211ull;}return h;
}
/* Private per-process cache. Only completed legacy stages and linked pairs
 * survive EGL recreation. Compilers are serialized by the graphics owner. */
#define SESSION_SETS 1024u
#define SESSION_WAYS 4u
#define SESSION_BUDGET (32u*1024u*1024u)
typedef struct SessionShader {
    char* key;
    size_t source_size, bytes, log_size;
    uint64_t hash, last_use, digest;
    int stage;
} SessionShader;
static SessionShader session_cache[SESSION_SETS][SESSION_WAYS];
static int session_cache_enabled;
static size_t session_cache_bytes;
static uint64_t session_clock;

void ps4glGLSLSetSessionCache(int enabled){
    session_cache_enabled=!!enabled;
    if(enabled)return;
    for(unsigned set=0;set<SESSION_SETS;++set)
        for(unsigned way=0;way<SESSION_WAYS;++way)free(session_cache[set][way].key);
    memset(session_cache,0,sizeof(session_cache));
    session_cache_bytes=0;
    session_clock=0;
}
static SessionShader* session_bucket(uint64_t hash,int stage){
    return session_cache[(hash^(uint64_t)stage*0x9e3779b97f4a7c15ull)%SESSION_SETS];
}
static int session_read(const char*source,int stage,uint32_t**words,size_t*bytes,char*log,size_t cap){
    if(!session_cache_enabled||stage<2)return 0;
    size_t length=strnlen(source,65537);
    if(length>65536)return 0;
    uint64_t hash=cache_hash(source,length);
    SessionShader* entries=session_bucket(hash,stage);
    for(unsigned way=0;way<SESSION_WAYS;++way){
        SessionShader* entry=&entries[way];
        if(!entry->key||entry->hash!=hash||entry->stage!=stage||entry->source_size!=length||
           memcmp(entry->key,source,length))continue;
        if(entry->bytes<20||entry->bytes>1048576||entry->bytes%4||entry->log_size>4096)continue;
        const char* payload=entry->key+length+entry->log_size+1;
        if(cache_hash(payload,entry->bytes)!=entry->digest||entry->key[length+entry->log_size]!=0)continue;
        uint32_t* out=malloc(entry->bytes);
        if(!out)return 0;
        memcpy(out,entry->key+length+entry->log_size+1,entry->bytes);
        diagnostic(log,cap,entry->key+length);
        entry->last_use=++session_clock;
        *words=out;*bytes=entry->bytes;
        return 1;
    }
    return 0;
}
static void session_write(const char*source,int stage,const uint32_t*words,size_t bytes,const char*log){
    if(!session_cache_enabled||stage<2||!words||bytes<20||bytes>1048576||bytes%4||words[0]!=0x07230203)return;
    size_t length=strnlen(source,65537),log_size=log?strnlen(log,4097):0;
    if(length>65536||log_size>4096)return;
    size_t cost=length+log_size+1+bytes;
    uint64_t hash=cache_hash(source,length);
    SessionShader* entries=session_bucket(hash,stage);
    SessionShader* chosen=&entries[0];
    for(unsigned way=0;way<SESSION_WAYS;++way){
        SessionShader* entry=&entries[way];
        if(entry->key&&entry->hash==hash&&entry->stage==stage&&entry->source_size==length&&
           !memcmp(entry->key,source,length)){entry->last_use=++session_clock;return;}
        if(!entry->key||entry->last_use<chosen->last_use)chosen=entry;
    }
    size_t prior=chosen->key?chosen->source_size+chosen->log_size+1+chosen->bytes:0;
    if(cost>SESSION_BUDGET-(session_cache_bytes-prior))return;
    char* data=malloc(cost);
    if(!data)return;
    memcpy(data,source,length);
    if(log_size)memcpy(data+length,log,log_size);
    data[length+log_size]=0;
    memcpy(data+length+log_size+1,words,bytes);
    free(chosen->key);
    *chosen=(SessionShader){data,length,bytes,log_size,hash,++session_clock,cache_hash(words,bytes),stage};
    session_cache_bytes=session_cache_bytes-prior+cost;
}
static int cache_path(char *path,size_t cap,const char*source,int stage){
 char marker[256];snprintf(marker,sizeof(marker),"%s/cordial-shader-cache-enabled",PS4GL_CACHE_ROOT);
 if(!disk_cache_enabled){int fd=open(marker,O_RDONLY);if(fd<0)return 0;close(fd);}
 size_t n=strlen(source);if(n>65536)return 0;
 snprintf(path,cap,"%s/%s/%04llx-%d.bin",PS4GL_CACHE_ROOT,disk_cache_enabled?"cordial-shader-cache-v4":"cordial-shader-cache",cache_hash(source,n)%2048,stage);return 1;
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
 int ok=session_read(source,stage,words,bytes,log,cap);
 if(!ok && (ok=cache_read_entry(source,stage,words,bytes,log,cap)))
    session_write(source,stage,*words,*bytes,log);
 if(ok)CACHE_COUNT(cache_hits);else CACHE_COUNT(cache_misses);return ok;
}
static void cache_write(const char*source,int stage,const uint32_t*words,size_t bytes,const char*log){
 session_write(source,stage,words,bytes,log);
 char path[128],tmp[144];if(!cache_path(path,sizeof(path),source,stage)||!words||bytes<20||bytes>1048576||bytes%4||words[0]!=0x07230203)return;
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
