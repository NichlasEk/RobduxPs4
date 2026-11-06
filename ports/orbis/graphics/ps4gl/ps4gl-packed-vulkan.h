/* Immutable packed vertices. Only the completed-command retirement gate may
 * clear used; invalidation never frees storage referenced by recorded draws. */
#define GPU_PACKED_SLOTS 512
#define GPU_PACKED_BUDGET (64u*1024u*1024u)
typedef struct PS4GLGpuPackedEntry {
  uint64_t token,age;
  VkBuffer buffer;
  VkDeviceMemory memory;
  size_t bytes,allocation;
  unsigned used,invalid;
} PS4GLGpuPackedEntry;
struct PS4GLGpuPackedCache { PS4GLGpuPackedEntry entries[GPU_PACKED_SLOTS]; uint64_t clock; };
static void drop_gpu_packed(PS4GLContext *ctx,PS4GLGpuPackedEntry *entry) {
  if(entry->buffer)vkDestroyBuffer(ctx->program_device,entry->buffer,NULL);
  if(entry->memory)vkFreeMemory(ctx->program_device,entry->memory,NULL);
  ctx->gpu_packed_bytes-=entry->allocation;
  *entry=(PS4GLGpuPackedEntry){0};
}
static void retire_packed_vertices(PS4GLContext *ctx,int all) {
  if(!ctx->gpu_packed_cache)return;
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i) {
    PS4GLGpuPackedEntry *entry=&ctx->gpu_packed_cache->entries[i];
    if(!entry->used && (all || (entry->invalid && !ctx->gpu_packed_recycle)))drop_gpu_packed(ctx,entry);
  }
}
static void discard_packed_vertices(PS4GLContext *ctx,uint64_t token) {
  if(!ctx->gpu_packed_cache)return;
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)
    if(ctx->gpu_packed_cache->entries[i].token==token)ctx->gpu_packed_cache->entries[i].invalid=1;
}
static void complete_packed_vertices(PS4GLContext *ctx) {
  if(!ctx->gpu_packed_cache)return;
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)ctx->gpu_packed_cache->entries[i].used=0;
  retire_packed_vertices(ctx,!ctx->gpu_packed_cache_enabled);
}
static int bind_packed_vertices(PS4GLContext *ctx,uint64_t token,const void *data,size_t bytes) {
  if(!ctx->command || !ctx->physical || !ctx->program_device || !token || !data || !bytes || bytes>GPU_PACKED_BUDGET)return 0;
  if(!ctx->gpu_packed_cache)ctx->gpu_packed_cache=calloc(1,sizeof(*ctx->gpu_packed_cache));
  if(!ctx->gpu_packed_cache){++ctx->gpu_packed_fallbacks;return 0;}
  struct PS4GLGpuPackedCache *cache=ctx->gpu_packed_cache;
  PS4GLGpuPackedEntry *entry=NULL;
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)if(cache->entries[i].token==token && !cache->entries[i].invalid && cache->entries[i].bytes==bytes) {
    entry=&cache->entries[i];++ctx->gpu_packed_hits;ctx->gpu_packed_hit_bytes+=bytes;break;
  }
  /* Refill only invalid, completed entries of exactly the requested size.
   * The existing used gate protects recorded commands and the same 64 MiB
   * budget includes retained allocations. Never overwrite a live cache hit. */
  if(!entry && ctx->gpu_packed_recycle) {
    for(unsigned i=0;i<GPU_PACKED_SLOTS;++i) {
      PS4GLGpuPackedEntry *candidate=&cache->entries[i];
      if(candidate->used || !candidate->invalid || candidate->bytes!=bytes)continue;
      void *mapped=NULL;
      if(vkMapMemory(ctx->program_device,candidate->memory,0,VK_WHOLE_SIZE,0,&mapped)!=VK_SUCCESS)continue;
      memcpy(mapped,data,bytes);vkUnmapMemory(ctx->program_device,candidate->memory);
      candidate->token=token;candidate->invalid=0;entry=candidate;
      ++ctx->gpu_packed_reuses;++ctx->gpu_packed_uploads;ctx->gpu_packed_upload_bytes+=bytes;
      break;
    }
  }
  if(!entry) {
    PS4GLGpuPackedEntry fresh={.token=token,.bytes=bytes};
    VkBufferCreateInfo ci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=bytes,.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT};
    if(vkCreateBuffer(ctx->program_device,&ci,NULL,&fresh.buffer)!=VK_SUCCESS)goto fail;
    VkMemoryRequirements req;vkGetBufferMemoryRequirements(ctx->program_device,fresh.buffer,&req);
    if(req.size>GPU_PACKED_BUDGET)goto fail;
    retire_packed_vertices(ctx,0);
    for(;;) {
      PS4GLGpuPackedEntry *oldest=NULL;
      for(unsigned i=0;i<GPU_PACKED_SLOTS;++i) {
        PS4GLGpuPackedEntry *candidate=&cache->entries[i];
        if(!candidate->token){if(!entry)entry=candidate;continue;}
        if(!candidate->used && (!oldest || candidate->age<oldest->age))oldest=candidate;
      }
      if(entry && req.size<=GPU_PACKED_BUDGET-ctx->gpu_packed_bytes)break;
      if(!oldest)goto fail;
      drop_gpu_packed(ctx,oldest);if(!entry)entry=oldest;
    }
    VkPhysicalDeviceMemoryProperties properties;vkGetPhysicalDeviceMemoryProperties(ctx->physical,&properties);
    uint32_t type=UINT32_MAX;
    for(uint32_t i=0;i<properties.memoryTypeCount;++i)if((req.memoryTypeBits&(1u<<i)) &&
      (properties.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){type=i;break;}
    if(type==UINT32_MAX)goto fail;
    VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
    void *mapped=NULL;
    if(vkAllocateMemory(ctx->program_device,&ai,NULL,&fresh.memory)!=VK_SUCCESS ||
       vkBindBufferMemory(ctx->program_device,fresh.buffer,fresh.memory,0)!=VK_SUCCESS ||
       vkMapMemory(ctx->program_device,fresh.memory,0,VK_WHOLE_SIZE,0,&mapped)!=VK_SUCCESS)goto fail;
    memcpy(mapped,data,bytes);vkUnmapMemory(ctx->program_device,fresh.memory);
    fresh.allocation=(size_t)req.size;ctx->gpu_packed_bytes+=fresh.allocation;
    *entry=fresh;++ctx->gpu_packed_uploads;ctx->gpu_packed_upload_bytes+=bytes;
    goto bind;
fail:
    if(fresh.buffer)vkDestroyBuffer(ctx->program_device,fresh.buffer,NULL);
    if(fresh.memory)vkFreeMemory(ctx->program_device,fresh.memory,NULL);
    ++ctx->gpu_packed_fallbacks;return 0;
  }
bind:
  entry->used=1;entry->age=++cache->clock;
  VkBuffer buffers[PS4GL_MAX_ATTRIBS];VkDeviceSize offsets[PS4GL_MAX_ATTRIBS]={0};
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)buffers[i]=entry->buffer;
  vkCmdBindVertexBuffers(ctx->command,0,PS4GL_MAX_ATTRIBS,buffers,offsets);
  return 1;
}
