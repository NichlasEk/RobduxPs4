/* Only unmapped CPU staging is retained. Active maps and immutable GPU
 * snapshots never enter this pool; reuse still copies the requested old bytes. */
void ps4glClearMapStaging(PS4GLContext* ctx){
  if(!ctx)return;
  for(unsigned i=0;i<PS4GL_MAP_STAGING_SLOTS;++i){ps4glBufferFree(ctx->map_staging[i].data);ctx->map_staging[i]=(PS4GLMapStaging){0};}
  ctx->map_staging_bytes=0;
}
static unsigned char* take_map_staging(PS4GLContext* ctx,size_t bytes,size_t* capacity){
  unsigned best=PS4GL_MAP_STAGING_SLOTS;
  if(!ctx->map_staging_transient)for(unsigned i=0;i<PS4GL_MAP_STAGING_SLOTS;++i)
    if(ctx->map_staging[i].data && ctx->map_staging[i].capacity>=bytes &&
       (best==PS4GL_MAP_STAGING_SLOTS || ctx->map_staging[i].capacity<ctx->map_staging[best].capacity))best=i;
  if(best<PS4GL_MAP_STAGING_SLOTS){
    PS4GLMapStaging block=ctx->map_staging[best];ctx->map_staging[best]=(PS4GLMapStaging){0};
    ctx->map_staging_bytes-=block.capacity;*capacity=block.capacity;
    if(ctx->timing.enabled)++ctx->map_staging_reuses;return block.data;
  }
  unsigned char* data=ps4glBufferAlloc(bytes);
  if(!data && ctx->map_staging_bytes){ps4glClearMapStaging(ctx);data=ps4glBufferAlloc(bytes);}
  *capacity=data?bytes:0;if(data && ctx->timing.enabled)++ctx->map_staging_allocations;return data;
}
static void return_map_staging(PS4GLContext* ctx,unsigned char* data,size_t capacity){
  if(!data)return;
  if(!ctx->map_staging_transient && capacity && capacity<=PS4GL_MAP_STAGING_LIMIT){
    unsigned slot=0;
    for(unsigned i=0;i<PS4GL_MAP_STAGING_SLOTS;++i)
      if(ctx->map_staging[i].capacity<ctx->map_staging[slot].capacity)slot=i;
    size_t previous=ctx->map_staging[slot].capacity;
    if((!previous || previous<capacity) && capacity<=PS4GL_MAP_STAGING_BUDGET-(ctx->map_staging_bytes-previous)){
      ps4glBufferFree(ctx->map_staging[slot].data);
      ctx->map_staging[slot]=(PS4GLMapStaging){data,capacity};ctx->map_staging_bytes+=capacity-previous;return;
    }
  }
  ps4glBufferFree(data);
}
