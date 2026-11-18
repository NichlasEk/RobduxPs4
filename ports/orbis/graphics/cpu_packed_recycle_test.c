/* Real pack/cache/invalidation code; allocator failure makes reuse observable. */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "ps4gl/ps4gl.h"
static unsigned fail_alloc,allocations,frees;
void *ps4glBufferAlloc(size_t n){if(fail_alloc)return NULL;void *p=malloc(n);if(p)++allocations;return p;}
void *ps4glBufferAllocZero(size_t n){void *p=ps4glBufferAlloc(n);if(p)memset(p,0,n);return p;}
void ps4glBufferFree(void *p){if(p){++frees;free(p);}}
size_t ps4glBufferDirectBytes(void){return 0;}
static PS4GLContext ctx;static PS4GLProgram program;
static void bounded(void){assert(ctx.pack_cache_bytes+ctx.pack_cache_pool_bytes<=64u*1024u*1024u);}
int main(void){
 assert(ps4glInit(&ctx,16,16));ps4glMakeCurrent(&ctx);
 enum {rows=1048576};size_t bytes=(size_t)rows*8;
 float *source=malloc(bytes),*out=malloc(bytes);assert(source&&out);
 for(unsigned i=0;i<rows*2;++i)source[i]=(float)(i%97);
 GLuint buffer;glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
 glBufferData(GL_ARRAY_BUFFER,bytes,source,GL_STATIC_DRAW);
 glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,NULL);glEnableVertexAttribArray(0);
 program.components[0]=2;program.input_types[0]=GL_FLOAT;program.vertex_stride=8;
 assert(ps4glPackVertices(&ctx,&program,8192,out));assert(!memcmp(out,source,65536));
 unsigned before=allocations;float value=123;
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);assert(!ctx.pack_cache_pool_bytes);
 assert(ps4glPackVertices(&ctx,&program,8192,out));assert(out[0]==value&&allocations==before+1);
 ctx.cpu_packed_recycle=1;value=321;
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);assert(ctx.pack_cache_pool_bytes==65536);
 assert(out[0]==123); /* Previously copied CPU output is independent. */
 before=allocations;fail_alloc=1;
 assert(ps4glPackVertices(&ctx,&program,8192,out));assert(out[0]==value);
 assert(ctx.cpu_packed_reuses==1&&allocations==before&&!ctx.pack_cache_pool_bytes);
 assert(!memcmp(out+1,source+1,65536-4));fail_alloc=0;bounded();
 /* Live hits are never refilled; an unrelated-sized miss cannot take an idle block. */
 uint64_t hits=ctx.pack_cache_hits,reuses=ctx.cpu_packed_reuses;
 assert(ps4glPackVertices(&ctx,&program,8192,out)&&ctx.pack_cache_hits==hits+1);
 value=456;glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);fail_alloc=1;
 assert(ps4glPackVertices(&ctx,&program,8193,out));assert(out[0]==value);
 assert(ctx.cpu_packed_reuses==reuses&&ctx.pack_cache_pool_bytes==65536);
 assert(glGetError()==GL_NO_ERROR);fail_alloc=0;
 ctx.cpu_packed_recycle=0;ps4glClearPackedPool(&ctx);assert(!ctx.pack_cache_pool_bytes);
 ctx.cpu_packed_recycle=1;
 /* A pool full of obsolete sizes must admit a newly hot size, not get stuck. */
 ps4glClearPackedCache(&ctx);
 for(unsigned i=0;i<32;++i)assert(ps4glPackVertices(&ctx,&program,8192+i,out));
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);assert(ctx.pack_cache_pool_bytes);
 assert(ps4glPackVertices(&ctx,&program,8256,out));
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);reuses=ctx.cpu_packed_reuses;
 fail_alloc=1;assert(ps4glPackVertices(&ctx,&program,8256,out));
 assert(ctx.cpu_packed_reuses==reuses+1&&out[0]==value);fail_alloc=0;
 bounded();ps4glClearPackedCache(&ctx);
 /* Different large keys pressure the shared live+idle budget, then invalidate all. */
 for(unsigned i=0;i<10;++i){assert(ps4glPackVertices(&ctx,&program,rows-i,out));bounded();}
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);bounded();assert(!ctx.pack_cache_bytes&&ctx.pack_cache_pool_bytes);
 assert(!ctx.attribs[0].object->packed_references);
 for(unsigned i=0;i<10;++i){assert(ps4glPackVertices(&ctx,&program,rows-32-i,out));bounded();}
 ps4glClearPackedCache(&ctx);
 ctx.cpu_packed_large=1;
 for(unsigned i=0;i<15;++i){
   assert(ps4glPackVertices(&ctx,&program,rows-i,out));
   assert(ctx.pack_cache_bytes+ctx.pack_cache_pool_bytes<=96u*1024u*1024u);
 }
 assert(ctx.pack_cache_bytes>64u*1024u*1024u);
 ps4glClearPackedCache(&ctx);ctx.cpu_packed_large=0;
 assert(!ctx.pack_cache_bytes&&!ctx.pack_cache_pool_bytes&&!ctx.packed_cache);
 assert(!ctx.attribs[0].object->packed_references);
 /* Adjacent logical sizes reuse the same backing page; keys and copy lengths remain exact. */
 ctx.cpu_packed_page_pool=1;
 assert(ps4glPackVertices(&ctx,&program,8192,out));
 glBufferSubData(GL_ARRAY_BUFFER,0,4,&value);
 before=allocations;reuses=ctx.cpu_packed_reuses;fail_alloc=1;
 out[8193*2]=999;
 assert(ps4glPackVertices(&ctx,&program,8193,out));
 assert(ctx.cpu_packed_reuses==reuses+1 && allocations==before && out[0]==value);
 assert(!memcmp(out+1,source+1,8193*8-4) && out[8193*2]==999);
 fail_alloc=0;bounded();ps4glClearPackedCache(&ctx);
 glDeleteBuffers(1,&buffer);ps4glDestroyBuffers(&ctx);assert(allocations==frees);
 free(source);free(out);puts("PASS CPU packed reuse: updated bytes, independent copies, exact-size/failure fallback, shared budget and complete cleanup");
 return 0;
}
