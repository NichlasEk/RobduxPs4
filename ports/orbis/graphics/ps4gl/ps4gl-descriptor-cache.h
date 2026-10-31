/* Only completed snapshots enter this bounded cache. Layout identity must
 * match and all shader-visible bindings are rewritten before the next draw. */
static void clear_descriptor_cache(PS4GLContext *ctx) {
  while(ctx->descriptor_cache_count){
    unsigned i=--ctx->descriptor_cache_count;
    vkDestroyDescriptorPool(ctx->program_device,ctx->descriptor_cache[i].pool,NULL);
    memset(&ctx->descriptor_cache[i],0,sizeof(ctx->descriptor_cache[i]));
  }
}
static int take_descriptor_cache(PS4GLContext *ctx,VkDescriptorSetLayout layout,PS4GLSnapshot *snap) {
  if(ctx->descriptor_cache_disabled)return 0;
  for(unsigned i=0;i<ctx->descriptor_cache_count;++i)if(ctx->descriptor_cache[i].layout==layout){
    snap->pool=ctx->descriptor_cache[i].pool;snap->set=ctx->descriptor_cache[i].set;snap->descriptor_layout=layout;
    ctx->descriptor_cache[i]=ctx->descriptor_cache[--ctx->descriptor_cache_count];
    memset(&ctx->descriptor_cache[ctx->descriptor_cache_count],0,sizeof(ctx->descriptor_cache[0]));
    ++ctx->descriptor_cache_reuses;return 1;
  }
  return 0;
}
static void retire_descriptor_snapshot(PS4GLContext *ctx,PS4GLSnapshot *snap) {
  if(!snap->pool)return;
  if(!ctx->descriptor_cache_disabled && snap->set && snap->descriptor_layout && ctx->descriptor_cache_count<PS4GL_DESCRIPTOR_CACHE_SLOTS){
    unsigned i=ctx->descriptor_cache_count++;
    ctx->descriptor_cache[i].pool=snap->pool;ctx->descriptor_cache[i].set=snap->set;
    ctx->descriptor_cache[i].layout=snap->descriptor_layout;
  }else vkDestroyDescriptorPool(ctx->program_device,snap->pool,NULL);
  snap->pool=VK_NULL_HANDLE;snap->set=VK_NULL_HANDLE;snap->descriptor_layout=VK_NULL_HANDLE;
}
