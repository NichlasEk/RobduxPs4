/* Only completed snapshots enter this bounded cache. Layout identity must
 * match and all shader-visible bindings are rewritten before the next draw. */
static void trim_descriptor_cache(PS4GLContext *ctx,unsigned limit) {
  while(ctx->descriptor_cache_count>limit){
    unsigned i=--ctx->descriptor_cache_count;
    vkDestroyDescriptorPool(ctx->program_device,ctx->descriptor_cache[i].pool,NULL);
    memset(&ctx->descriptor_cache[i],0,sizeof(ctx->descriptor_cache[i]));
  }
}
static void clear_descriptor_cache(PS4GLContext *ctx) {trim_descriptor_cache(ctx,0);}
static int take_descriptor_cache(PS4GLContext *ctx,VkDescriptorSetLayout layout,PS4GLSnapshot *snap) {
  if(ctx->descriptor_cache_disabled)return 0;
  for(unsigned i=0;i<ctx->descriptor_cache_count;++i)if(ctx->descriptor_cache[i].layout==layout){
    snap->pool=ctx->descriptor_cache[i].pool;snap->set=ctx->descriptor_cache[i].set;snap->descriptor_layout=layout;
    ctx->descriptor_cache[i]=ctx->descriptor_cache[--ctx->descriptor_cache_count];
    memset(&ctx->descriptor_cache[ctx->descriptor_cache_count],0,sizeof(ctx->descriptor_cache[0]));
    ++ctx->descriptor_cache_reuses;return 1;
  }
  ++ctx->descriptor_cache_misses;return 0;
}
static void retire_descriptor_snapshot(PS4GLContext *ctx,PS4GLSnapshot *snap) {
  if(!snap->pool)return;
  unsigned slot=PS4GL_DESCRIPTOR_CACHE_SLOTS;
  if(!ctx->descriptor_cache_disabled && snap->set && snap->descriptor_layout && ctx->descriptor_cache_limit){
    if(ctx->descriptor_cache_count<ctx->descriptor_cache_limit && ctx->descriptor_cache_count<PS4GL_DESCRIPTOR_CACHE_SLOTS)
      slot=ctx->descriptor_cache_count++;
    else if(!ctx->descriptor_cache_keep_first && ctx->descriptor_cache_count){
      /* Cached pools are completed and not referenced by queued draws. Evict
       * the oldest returned pool, so unused layouts cannot pin every slot. */
      slot=0;
      for(unsigned i=1;i<ctx->descriptor_cache_count;++i)
        if(ctx->descriptor_cache[i].age<ctx->descriptor_cache[slot].age)slot=i;
      vkDestroyDescriptorPool(ctx->program_device,ctx->descriptor_cache[slot].pool,NULL);
      ++ctx->descriptor_cache_evictions;
    }
  }
  if(slot<PS4GL_DESCRIPTOR_CACHE_SLOTS){
    ctx->descriptor_cache[slot].pool=snap->pool;ctx->descriptor_cache[slot].set=snap->set;
    ctx->descriptor_cache[slot].layout=snap->descriptor_layout;
    ctx->descriptor_cache[slot].age=++ctx->descriptor_cache_clock;
  }else {++ctx->descriptor_cache_evictions;vkDestroyDescriptorPool(ctx->program_device,snap->pool,NULL);}
  snap->pool=VK_NULL_HANDLE;snap->set=VK_NULL_HANDLE;snap->descriptor_layout=VK_NULL_HANDLE;
}
