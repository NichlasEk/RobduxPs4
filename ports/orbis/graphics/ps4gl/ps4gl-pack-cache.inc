/* Immutable CPU-packed vertices, optionally mirrored in a persistent GPU cache.
 * Unique tokens retire GPU copies without freeing queued draws. Buffer writes
 * invalidate by object, including deleted objects retained by inactive VAOs. */
#define PACK_CACHE_SLOTS 512
#define PACK_CACHE_BUDGET (64u*1024u*1024u)
typedef struct PackedKey {
  PS4GLAttrib attribs[PS4GL_MAX_ATTRIBS];
  unsigned components[PS4GL_MAX_ATTRIBS];
  GLenum types[PS4GL_MAX_ATTRIBS];
  GLsizei count,instances;
  GLint first;
  unsigned scalar,full_prefix,unorm8,typed,skip_prefix_zero,native_vertex_fetch;
  size_t stride;
} PackedKey;
struct PS4GLPackedCache {
  /* Keep the slot search contiguous. Only a matching capacity needs its
   * full attribute key, and the LRU scan needs no attribute data. */
  struct { void *data; size_t capacity; uint64_t age,token; unsigned uploaded; } entries[PACK_CACHE_SLOTS];
  PackedKey keys[PACK_CACHE_SLOTS];
  struct { void *data; size_t bytes; uint64_t age; } idle[32];
  uint64_t clock;
};
static unsigned oldest_packed_pool(const struct PS4GLPackedCache *cache){
  unsigned oldest=32;
  for(unsigned i=0;i<32;++i)if(cache->idle[i].data &&
      (oldest==32 || cache->idle[i].age<cache->idle[oldest].age))oldest=i;
  return oldest;
}
static void drop_packed_pool(PS4GLContext *ctx,unsigned i){
  struct PS4GLPackedCache *cache=ctx->packed_cache;
  ctx->pack_cache_pool_bytes-=cache->idle[i].bytes;
  ps4glBufferFree(cache->idle[i].data);memset(&cache->idle[i],0,sizeof(cache->idle[i]));
}
static void trim_packed_pool(PS4GLContext *ctx,size_t limit){
  while(ctx->pack_cache_pool_bytes>limit){
    unsigned i=oldest_packed_pool(ctx->packed_cache);if(i==32)break;
    drop_packed_pool(ctx,i);
  }
}
void ps4glClearPackedPool(PS4GLContext *ctx){
  if(ctx && ctx->packed_cache)trim_packed_pool(ctx,0);
}
static void *take_packed_pool(PS4GLContext *ctx,size_t bytes){
  if(!ctx->cpu_packed_recycle)return NULL;
  struct PS4GLPackedCache *cache=ctx->packed_cache;
  for(unsigned i=0;i<32;++i)if(cache->idle[i].data && cache->idle[i].bytes==bytes){
    void *data=cache->idle[i].data;memset(&cache->idle[i],0,sizeof(cache->idle[i]));
    ctx->pack_cache_pool_bytes-=bytes;++ctx->cpu_packed_reuses;return data;
  }
  return NULL;
}
static void drop_packed_entry(PS4GLContext *ctx,unsigned i) {
  struct PS4GLPackedCache *cache=ctx->packed_cache;
  if(cache->entries[i].token && ctx->discard_packed_vertices)
    ctx->discard_packed_vertices(ctx,cache->entries[i].token);
  if(cache->entries[i].data)for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) {
    const PS4GLAttrib *attrib=&cache->keys[i].attribs[a];
    if(attrib->enabled && attrib->object)--attrib->object->packed_references;
  }
  ctx->pack_cache_bytes-=cache->entries[i].capacity;
  void *data=cache->entries[i].data;size_t bytes=cache->entries[i].capacity;
  /* CPU snapshots are copied synchronously into separate GPU allocations.
   * Invalidation can retain this storage, never the GPU owner's payload. */
  if(data && ctx->cpu_packed_recycle){
    unsigned slot=32;
    for(unsigned j=0;j<32;++j)if(!cache->idle[j].data){slot=j;break;}
    /* Changing mesh sizes filled the first pool with obsolete blocks and
     * permanently excluded hot sizes. Replace its oldest idle entry. */
    if(slot==32){slot=oldest_packed_pool(cache);drop_packed_pool(ctx,slot);}
    cache->idle[slot].data=data;cache->idle[slot].bytes=bytes;cache->idle[slot].age=++cache->clock;
    ctx->pack_cache_pool_bytes+=bytes;data=NULL;
  }
  ps4glBufferFree(data);
  memset(&cache->entries[i],0,sizeof(cache->entries[i]));
}
void ps4glClearPackedCache(PS4GLContext *ctx) {
  if(!ctx || !ctx->packed_cache)return;
  for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)drop_packed_entry(ctx,i);
  ps4glClearPackedPool(ctx);
  free(ctx->packed_cache);ctx->packed_cache=NULL;
}
static void invalidate_packed_buffer(PS4GLContext *ctx,const PS4GLBuffer *buffer) {
  if(!ctx || !ctx->packed_cache)return;
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_INVALIDATION);
  /* Uniform-only writes cannot invalidate vertices. Counts belong to the
   * object, not its reusable GL name, and include every cached attribute. */
  if(!ctx->pack_invalidation_scan && !buffer->packed_references) {
    if(ctx->timing.enabled)++ctx->pack_invalidation_skips;return;
  }
  if(ctx->timing.enabled)++ctx->pack_invalidation_scans;
  for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)if(ctx->packed_cache->entries[i].data)
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a) {
      const PS4GLAttrib *attrib=&ctx->packed_cache->keys[i].attribs[a];
      if(attrib->enabled && attrib->object==buffer) {
        drop_packed_entry(ctx,i);++ctx->pack_cache_invalidations;break;
      }
    }
}
static const void *cached_packed_vertices(PS4GLContext *ctx,const PS4GLProgram *p,
    GLsizei count,GLsizei instances,GLint first,uint64_t *token,unsigned **uploaded) {
  size_t bytes=(size_t)(count>instances?count:instances)*p->vertex_stride;
  size_t capacity;
  PackedKey key;struct PS4GLPackedCache *cache;
  {
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_LOOKUP);

    /* Small dynamic UI batches are cheaper to pack than to retain. A failed
     * optional allocation must fall back without changing the GL error. */
    if(!ctx->pack_cache_enabled || bytes<65536 || bytes>8u*1024u*1024u) {
      return NULL;
    }
    if(!ctx->packed_cache)ctx->packed_cache=calloc(1,sizeof(*ctx->packed_cache));
    if(!ctx->packed_cache)return NULL;
    /* Adjacent mesh sizes may share backing capacity. The key, packing and
     * GPU upload still use the exact logical vertex count. */
    capacity=ctx->cpu_packed_page_pool ? ps4glBufferPageCapacity(bytes) : bytes;
    memset(&key,0,sizeof(key));
    key.count=count;key.instances=instances;key.first=first;key.stride=p->vertex_stride;
    key.skip_prefix_zero=ctx->pack_skip_prefix_zero;key.native_vertex_fetch=ctx->native_vertex_fetch;
    key.scalar=ctx->pack_scalar;key.full_prefix=ctx->pack_full_prefix;key.unorm8=ctx->pack_unorm8;key.typed=ctx->pack_typed;
    for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a)if(p->components[a]) {
      key.components[a]=p->components[a];key.types[a]=p->input_types[a];
      key.attribs[a]=ctx->attribs[a];
    }
    cache=ctx->packed_cache;
    for(unsigned i=0;i<PACK_CACHE_SLOTS;++i)if(cache->entries[i].data &&
        cache->entries[i].capacity==capacity && !memcmp(&cache->keys[i],&key,sizeof(key))) {
      cache->entries[i].age=++cache->clock;
      ++ctx->pack_cache_hits;ctx->pack_cache_hit_bytes+=bytes;
      if(uploaded)*uploaded=&cache->entries[i].uploaded;
      *token=cache->entries[i].token;return cache->entries[i].data;
    }
  }
  ++ctx->pack_cache_misses;
  const size_t budget=ctx->cpu_packed_large ? PACK_CACHE_BUDGET + PACK_CACHE_BUDGET/2 : PACK_CACHE_BUDGET;
  unsigned slot=PACK_CACHE_SLOTS;void *copy;
  {
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_ALLOCATE);
    copy=take_packed_pool(ctx,capacity);
    for(;;) {
      /* Idle and live CPU payloads share the original budget. A miss may
       * release idle storage, then evict live entries under the existing LRU. */
      trim_packed_pool(ctx,capacity<=budget-ctx->pack_cache_bytes?
          budget-ctx->pack_cache_bytes-capacity:0);
      unsigned oldest=PACK_CACHE_SLOTS;
      for(unsigned i=0;i<PACK_CACHE_SLOTS;++i) {
        if(!cache->entries[i].data){if(slot==PACK_CACHE_SLOTS)slot=i;continue;}
        if(oldest==PACK_CACHE_SLOTS || cache->entries[i].age<cache->entries[oldest].age)oldest=i;
      }
      if(slot!=PACK_CACHE_SLOTS && capacity<=budget-ctx->pack_cache_bytes)break;
      if(oldest==PACK_CACHE_SLOTS)break;
      if(ctx->timing.enabled){
        if(slot==PACK_CACHE_SLOTS)++ctx->cpu_packed_slot_evictions;
        else ++ctx->cpu_packed_budget_evictions;
      }
      drop_packed_entry(ctx,oldest);if(slot==PACK_CACHE_SLOTS)slot=oldest;
      if(!copy)copy=take_packed_pool(ctx,capacity);
    }
    if(!copy){
      copy=ps4glBufferAlloc(capacity);
      if(copy){
        ++ctx->cpu_packed_allocations;
        if(ctx->timing.enabled){
          unsigned bin=bytes<=128u*1024 ? 0 : bytes<=512u*1024 ? 1 : bytes<=2u*1024*1024 ? 2 : 3;
          ++ctx->cpu_packed_size_allocations[bin];
        }
      }
    }
    if(!copy || slot==PACK_CACHE_SLOTS) {
      ps4glBufferFree(copy);return NULL;
    }
  }
  pack_uncached_instances(ctx,p,count,instances,first,copy);
  cache->keys[slot]=key;cache->entries[slot].data=copy;
  for(unsigned a=0;a<PS4GL_MAX_ATTRIBS;++a)
    if(key.attribs[a].enabled && key.attribs[a].object)++key.attribs[a].object->packed_references;
  cache->entries[slot].capacity=capacity;cache->entries[slot].age=++cache->clock;
  cache->entries[slot].token=ctx->next_packed_token==UINT64_MAX?0:++ctx->next_packed_token;
  ctx->pack_cache_bytes+=capacity;
  if(uploaded)*uploaded=&cache->entries[slot].uploaded;
  *token=cache->entries[slot].token;return copy;
}
static void pack_validated_instances(PS4GLContext *ctx,const PS4GLProgram *p,
    GLsizei count,GLsizei instances,GLint first,void *dest) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK);
  uint64_t token=0;
  const void *copy=cached_packed_vertices(ctx,p,count,instances,first,&token,NULL);
  if(copy){
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_COPY);
    /* Match uncached packing: leave unreachable vertex rows untouched.
     * Constants and instance attributes still need data from row zero. */
    size_t skip=0;
    if(first>0 && ctx->pack_skip_prefix_zero && !ctx->pack_full_prefix) {
      skip=(size_t)first*p->vertex_stride;
      for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)
        if(p->components[i] && (!ctx->attribs[i].enabled || ctx->attribs[i].divisor)) {
          skip=0;break;
        }
    }
    size_t bytes=(size_t)(count>instances?count:instances)*p->vertex_stride;
    memcpy((unsigned char *)dest+skip,(const unsigned char *)copy+skip,bytes-skip);
  }
  else pack_uncached_instances(ctx,p,count,instances,first,dest);
}
static int bind_validated_vertices(PS4GLContext *ctx,const PS4GLProgram *p,
    GLsizei count,GLsizei instances,GLint first) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK);
  uint64_t token=0;
  unsigned *uploaded=NULL;
  const void *copy=cached_packed_vertices(ctx,p,count,instances,first,&token,&uploaded);
  if(!copy || !token)return 0;
  {
    PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_PACK_BIND);
    uint64_t before=ctx->gpu_packed_uploads;
    /* Keep absolute GPU vertex IDs. Instance-rate attributes can consume
     * rows before the first vertex, so they require the full payload. */
    size_t skip=0;
    if(ctx->gpu_packed_suffix && first>0){
      skip=(size_t)first*p->vertex_stride;
      for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)
        if(p->components[i] && ctx->attribs[i].divisor){skip=0;break;}
    }
    int bound=ctx->bind_packed_vertices(ctx,token,copy,
      (size_t)(count>instances?count:instances)*p->vertex_stride,skip);
    if(bound && ctx->gpu_packed_uploads!=before){
      if(*uploaded)++ctx->gpu_packed_reuploads;
      *uploaded=1;
    }
    return bound;
  }
}
