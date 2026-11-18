/* Immutable packed vertices. Each recording pins a slot once; completion
 * releases only that recording. Invalidation never frees a referenced slot. */
#define GPU_PACKED_SLOTS PS4GL_GPU_PACKED_SLOTS
#define GPU_PACKED_BUDGET (64u*1024u*1024u)
typedef struct PS4GLGpuPackedEntry {
  uint64_t token,age;
  VkBuffer buffer;
  VkDeviceMemory memory;
  size_t bytes,capacity,allocation;
  unsigned used,invalid; /* used counts recording owners, not draw calls. */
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
/* Caller must establish completion for this bundle. Other recordings may
 * still pin these slots; slot identity cannot change while used is nonzero. */
static void complete_packed_recording(PS4GLContext *ctx,PS4GLRecordingResources *recording) {
  if(!ctx->gpu_packed_cache)return;
  for(unsigned word=0;word<GPU_PACKED_SLOTS/32;++word) {
    uint32_t bits=recording->gpu_packed_pins[word];
    while(bits) {
      unsigned bit=(unsigned)__builtin_ctz(bits);
      PS4GLGpuPackedEntry *entry=&ctx->gpu_packed_cache->entries[word*32+bit];
      if(entry->used)--entry->used;
      bits&=bits-1;
    }
    recording->gpu_packed_pins[word]=0;
  }
  retire_packed_vertices(ctx,!ctx->gpu_packed_cache_enabled);
}
static void complete_packed_vertices(PS4GLContext *ctx) {
  complete_packed_recording(ctx,&ctx->recording);
}
static int bind_packed_vertices(PS4GLContext *ctx,uint64_t token,const void *data,size_t bytes,size_t skip) {
  if(!ctx->command || !ctx->physical || !ctx->program_device || !token || !data || skip>=bytes || bytes>GPU_PACKED_BUDGET)return 0;
  if(!ctx->gpu_packed_cache)ctx->gpu_packed_cache=calloc(1,sizeof(*ctx->gpu_packed_cache));
  if(!ctx->gpu_packed_cache){++ctx->gpu_packed_fallbacks;return 0;}
  struct PS4GLGpuPackedCache *cache=ctx->gpu_packed_cache;
  PS4GLGpuPackedEntry *entry=NULL;
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)if(cache->entries[i].token==token && !cache->entries[i].invalid && cache->entries[i].bytes==bytes) {
    entry=&cache->entries[i];++ctx->gpu_packed_hits;ctx->gpu_packed_hit_bytes+=bytes;break;
  }
  /* Refill only invalid, completed buffers within the VkBuffer creation size.
   * The existing used gate protects recorded commands and the same 64 MiB
   * budget includes retained allocations. Never overwrite a live cache hit. */
  if(!entry && ctx->gpu_packed_recycle) {
    PS4GLGpuPackedEntry *best=NULL;
    for(unsigned i=0;i<GPU_PACKED_SLOTS;++i) {
      PS4GLGpuPackedEntry *candidate=&cache->entries[i];
      if(candidate->used || !candidate->invalid || candidate->capacity<bytes)continue;
      if(candidate->capacity==bytes){best=candidate;break;}
      if(ctx->gpu_packed_fit && (!best || candidate->capacity<best->capacity))best=candidate;
    }
    if(best){
      void *mapped=NULL;
      if(vkMapMemory(ctx->program_device,best->memory,0,VK_WHOLE_SIZE,0,&mapped)==VK_SUCCESS){
        memcpy((unsigned char*)mapped+skip,(const unsigned char*)data+skip,bytes-skip);vkUnmapMemory(ctx->program_device,best->memory);
        best->token=token;best->bytes=bytes;best->invalid=0;entry=best;
        if(best->capacity!=bytes)++ctx->gpu_packed_fit_reuses;
        ++ctx->gpu_packed_reuses;++ctx->gpu_packed_uploads;ctx->gpu_packed_upload_bytes+=bytes-skip;ctx->gpu_packed_skipped_bytes+=skip;
      }
    }
  }
  if(!entry) {
    PS4GLGpuPackedEntry fresh={.token=token,.bytes=bytes,.capacity=bytes};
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
    memcpy((unsigned char*)mapped+skip,(const unsigned char*)data+skip,bytes-skip);vkUnmapMemory(ctx->program_device,fresh.memory);
    fresh.allocation=(size_t)req.size;ctx->gpu_packed_bytes+=fresh.allocation;
    *entry=fresh;++ctx->gpu_packed_uploads;ctx->gpu_packed_upload_bytes+=bytes-skip;ctx->gpu_packed_skipped_bytes+=skip;
    goto bind;
fail:
    if(fresh.buffer)vkDestroyBuffer(ctx->program_device,fresh.buffer,NULL);
    if(fresh.memory)vkFreeMemory(ctx->program_device,fresh.memory,NULL);
    ++ctx->gpu_packed_fallbacks;return 0;
  }
bind:;
  unsigned slot=(unsigned)(entry-cache->entries),word=slot/32;
  uint32_t bit=UINT32_C(1)<<(slot%32);
  if(!(ctx->recording.gpu_packed_pins[word]&bit)) {
    ctx->recording.gpu_packed_pins[word]|=bit;
    ++entry->used;
  }
  entry->age=++cache->clock;
  VkBuffer buffers[PS4GL_MAX_ATTRIBS];VkDeviceSize offsets[PS4GL_MAX_ATTRIBS]={0};
  for(unsigned i=0;i<PS4GL_MAX_ATTRIBS;++i)buffers[i]=entry->buffer;
  vkCmdBindVertexBuffers(ctx->command,0,PS4GL_MAX_ATTRIBS,buffers,offsets);
  return 1;
}
