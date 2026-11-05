/* CPU-only immutable packed vertices. GPU uploads still get separate snapshots
 * and keep their existing fence lifetime. Buffer writes invalidate by object,
 * including deleted objects retained by inactive VAOs. */
#define PACK_CACHE_SLOTS 512
#define PACK_CACHE_BUDGET (64u*1024u*1024u)
typedef struct PackedKey {
  PS4GLAttrib attribs[PS4GL_MAX_ATTRIBS];
  unsigned components[PS4GL_MAX_ATTRIBS];
  GLenum types[PS4GL_MAX_ATTRIBS];
  GLsizei count,instances;
  GLint first;
  unsigned scalar,full_prefix;
  size_t stride;
} PackedKey;
struct PS4GLPackedCache {
  struct { PackedKey key; void *data; size_t bytes; uint64_t age; } entries[PACK_CACHE_SLOTS];
  uint64_t clock;
};
static void drop_packed_entry(PS4GLContext *ctx,unsigned i) {
  struct PS4GLPackedCache *cache=ctx->packed_cache;
  ctx->pack_cache_bytes-=cache->entries[i].bytes;
  ps4glBufferFree(cache->entries[i].data);
  memset(&cache->entries[i],0,sizeof(cache->entries[i]));
}
void ps4glClearPackedCache(PS4GLContext *ctx) {
  if(!ctx || !ctx->packed_cache)return;
  for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)drop_packed_entry(ctx,i);
  free(ctx->packed_cache);ctx->packed_cache=NULL;
}
static void invalidate_packed_buffer(PS4GLContext *ctx,const PS4GLBuffer *buffer) {
  if(!ctx || !ctx->packed_cache)return;
  for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)if(ctx->packed_cache->entries[i].data)
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) {
      const PS4GLAttrib *attrib=&ctx->packed_cache->entries[i].key.attribs[a];
      if(attrib->enabled && attrib->object==buffer) {
        drop_packed_entry(ctx,i);++ctx->pack_cache_invalidations;break;
      }
    }
}
static void pack_validated_instances(PS4GLContext *ctx,const PS4GLProgram *p,
    GLsizei count,GLsizei instances,GLint first,void *dest) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK);
  size_t rows=count>instances?(size_t)count:(size_t)instances;
  size_t bytes=rows*p->vertex_stride;
  /* Small dynamic UI batches are cheaper to pack than to retain. A failed
   * optional allocation must fall back without changing the GL error. */
  if(!ctx->pack_cache_enabled || bytes<65536 || bytes>8u*1024u*1024u) {
    pack_uncached_instances(ctx,p,count,instances,first,dest);return;
  }
  if(!ctx->packed_cache)ctx->packed_cache=calloc(1,sizeof(*ctx->packed_cache));
  if(!ctx->packed_cache){pack_uncached_instances(ctx,p,count,instances,first,dest);return;}
  PackedKey key;memset(&key,0,sizeof(key));
  key.count=count;key.instances=instances;key.first=first;key.stride=p->vertex_stride;
  key.scalar=ctx->pack_scalar;key.full_prefix=ctx->pack_full_prefix;
  for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a)if(p->components[a]) {
    key.components[a]=p->components[a];key.types[a]=p->input_types[a];
    key.attribs[a]=ctx->attribs[a];
  }
  struct PS4GLPackedCache *cache=ctx->packed_cache;
  for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)if(cache->entries[i].data &&
      cache->entries[i].bytes==bytes && !memcmp(&cache->entries[i].key,&key,sizeof(key))) {
    memcpy(dest,cache->entries[i].data,bytes);cache->entries[i].age=++cache->clock;
    ++ctx->pack_cache_hits;ctx->pack_cache_hit_bytes+=bytes;return;
  }
  ++ctx->pack_cache_misses;
  unsigned slot=PACK_CACHE_SLOTS;
  while(slot==PACK_CACHE_SLOTS || bytes>PACK_CACHE_BUDGET-ctx->pack_cache_bytes) {
    unsigned oldest=PACK_CACHE_SLOTS;
    for(unsigned i=0;i<PACK_CACHE_SLOTS;++i) {
      if(!cache->entries[i].data){if(slot==PACK_CACHE_SLOTS)slot=i;continue;}
      if(oldest==PACK_CACHE_SLOTS || cache->entries[i].age<cache->entries[oldest].age)oldest=i;
    }
    if(slot!=PACK_CACHE_SLOTS && bytes<=PACK_CACHE_BUDGET-ctx->pack_cache_bytes)break;
    if(oldest==PACK_CACHE_SLOTS)break;
    drop_packed_entry(ctx,oldest);if(slot==PACK_CACHE_SLOTS)slot=oldest;
  }
  void *copy=ps4glBufferAlloc(bytes);
  if(!copy || slot==PACK_CACHE_SLOTS) {
    ps4glBufferFree(copy);pack_uncached_instances(ctx,p,count,instances,first,dest);return;
  }
  pack_uncached_instances(ctx,p,count,instances,first,copy);
  memcpy(dest,copy,bytes);
  cache->entries[slot].key=key;cache->entries[slot].data=copy;
  cache->entries[slot].bytes=bytes;cache->entries[slot].age=++cache->clock;
  ctx->pack_cache_bytes+=bytes;
}
