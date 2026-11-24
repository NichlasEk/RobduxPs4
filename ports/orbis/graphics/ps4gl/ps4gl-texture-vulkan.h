#include "ps4gl-texture-transition.h"
#include "../../runtime/resource_event.h"
int ps4glCreateMipSnapshot(PS4GLContext*,const PS4GLTexture*,unsigned,const unsigned char*const*,PS4GLTextureSnapshot*);
/* Immutable coherent textures. Transitions either use the serial uploader or
 * defer into the complete draw snapshot, outside its active render pass. */
static void destroy_texture_snapshot(VkDevice device, PS4GLTextureSnapshot *t) {
  if(t->borrowed_snapshot) { *t=(PS4GLTextureSnapshot){0}; return; }
  if(t->sampler) vkDestroySampler(device,t->sampler,NULL);
  if(t->view && !t->borrowed_view) vkDestroyImageView(device,t->view,NULL);
  if(t->image) vkDestroyImage(device,t->image,NULL);
  if(t->memory) vkFreeMemory(device,t->memory,NULL);
  *t=(PS4GLTextureSnapshot){0};
}
#include "ps4gl-texture-cache.h"
static void texture_snapshot_key(PS4GLTextureSnapshot *t, const PS4GLTexture *source) {
  t->source_name=source->name; t->source_revision=source->revision; t->source_target=source->render_target;
  t->min_filter=source->min_filter; t->mag_filter=source->mag_filter;
  t->wrap_s=source->wrap_s; t->wrap_t=source->wrap_t;t->wrap_r=source->wrap_r;
}
#include "ps4gl-cube-vulkan.h"
static int uncached_texture_snapshot(PS4GLContext *ctx, const PS4GLTexture *source, PS4GLTextureSnapshot *t) {
  VkDevice device=ctx->program_device;
  if(source->target==GL_TEXTURE_CUBE_MAP)return cube_texture_snapshot(ctx,source,t);
  if(source->internal_format==GL_RGB10_A2 && !source->render_target){
    const unsigned char* levels[]={source->pixels};
    int ok=ps4glCreateMipSnapshot(ctx,source,1,levels,t);
    if(ok){texture_snapshot_key(t,source);++ctx->texture_snapshot_uploads;}
    return ok;
  }
  if(source->target==GL_TEXTURE_3D){
    if(!source->volume_depth || source->height%(GLsizei)source->volume_depth)return 0;
    const unsigned char* levels[PS4GL_MIP_LEVELS]={source->pixels};size_t offset=0;
    PS4GLTexture volume=*source;volume.height/=source->volume_depth;
    unsigned w=volume.width,h=volume.height,d=source->volume_depth;
    unsigned count=source->min_filter>=GL_NEAREST_MIPMAP_NEAREST&&source->min_filter<=GL_LINEAR_MIPMAP_LINEAR?source->mip_count:1;
    for(unsigned i=1;i<count;++i){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;levels[i]=source->mip_pixels+offset;offset+=(size_t)w*h*d*4;}
    int ok=ps4glCreateMipSnapshot(ctx,&volume,count,levels,t);
    if(ok){texture_snapshot_key(t,source);++ctx->texture_snapshot_uploads;}return ok;
  }
  if(source->min_filter>=GL_NEAREST_MIPMAP_NEAREST && source->min_filter<=GL_LINEAR_MIPMAP_LINEAR){
    const unsigned char* levels[PS4GL_MIP_LEVELS]={source->pixels};size_t offset=0;
    unsigned w=source->width,h=source->height;
    for(unsigned i=1;i<source->mip_count;++i){
      w=w>1?w/2:1;h=h>1?h/2:1;levels[i]=source->mip_pixels+offset;offset+=(size_t)w*h*4;
    }
    PS4GLTexture captured=*source;captured.render_target=0;
    int ok=ps4glCreateMipSnapshot(ctx,&captured,source->mip_count,levels,t);
    if(ok)texture_snapshot_key(t,source);
    if(ok)++ctx->texture_snapshot_uploads;
    return ok;
  }
  if(source->render_target) {
    pin_render_target(ctx,source->render_target);
    t->view=ctx->targets[source->render_target-1].view; t->borrowed_view=1;
    goto sampler;
  }
  VkImageCreateInfo ci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
    .format=ps4glColorFormat(source->internal_format),.extent={(uint32_t)source->width,(uint32_t)source->height,1},
    .mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_LINEAR,
    .usage=VK_IMAGE_USAGE_SAMPLED_BIT,.initialLayout=VK_IMAGE_LAYOUT_PREINITIALIZED};
  if(vkCreateImage(device,&ci,NULL,&t->image)!=VK_SUCCESS) return 0;
  VkMemoryRequirements req; vkGetImageMemoryRequirements(device,t->image,&req);
  VkPhysicalDeviceMemoryProperties properties; vkGetPhysicalDeviceMemoryProperties(ctx->physical,&properties);
  uint32_t type=UINT32_MAX;
  for(uint32_t i=0;i<properties.memoryTypeCount;++i) if((req.memoryTypeBits&(1u<<i)) &&
      (properties.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) { type=i; break; }
  if(type==UINT32_MAX) return 0;
  VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
  if(vkAllocateMemory(device,&ai,NULL,&t->memory)!=VK_SUCCESS || vkBindImageMemory(device,t->image,t->memory,0)!=VK_SUCCESS) return 0;
  t->allocation_bytes=(size_t)req.size;
  VkImageSubresource sub={.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT}; VkSubresourceLayout layout;
  vkGetImageSubresourceLayout(device,t->image,&sub,&layout);
  size_t row=(size_t)source->width*4;
  if(layout.rowPitch<row || layout.offset>req.size || row>req.size-layout.offset ||
      (uint64_t)(source->height-1)>(req.size-layout.offset-row)/layout.rowPitch) return 0;
  void *mapped;
  if(vkMapMemory(device,t->memory,0,VK_WHOLE_SIZE,0,&mapped)!=VK_SUCCESS) return 0;
  for(GLsizei y=0;y<source->height;++y) memcpy((char *)mapped+layout.offset+(size_t)y*layout.rowPitch,source->pixels+(size_t)y*row,row);
  vkUnmapMemory(device,t->memory);
  VkImageViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=t->image,
    .viewType=VK_IMAGE_VIEW_TYPE_2D,.format=ps4glColorFormat(source->internal_format),.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
  if(vkCreateImageView(device,&vi,NULL,&t->view)!=VK_SUCCESS) return 0;
sampler:;
  VkSamplerCreateInfo si={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
    .minFilter=source->min_filter==GL_LINEAR ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
    .magFilter=source->mag_filter==GL_LINEAR ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
    .mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST,
    .addressModeU=source->wrap_s==GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    .addressModeV=source->wrap_t==GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    .addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
  if(vkCreateSampler(device,&si,NULL,&t->sampler)!=VK_SUCCESS) return 0;
  if(t->borrowed_view) { texture_snapshot_key(t,source); return 1; }
  int ok=ps4glPrepareTextureTransition(ctx,t,1);
  if(ok) { texture_snapshot_key(t,source); ++ctx->texture_snapshot_uploads; }
  return ok;
}

/* Bounded metadata only: trace cache misses after warming without dumping
 * pixels or changing cache policy. Logging windows are diagnostic, not FPS controls. */
static int texture_snapshot(PS4GLContext *ctx,const PS4GLTexture *source,PS4GLTextureSnapshot *t) {
  PS4GL_PROFILE(&ctx->timing,PS4GL_TIME_TEXTURE);
  const PS4GLTextureSnapshot *cached=find_texture_snapshot(ctx,source);
  if(cached){if(cached->borrowed_view)pin_render_target(ctx,cached->source_target);borrow_texture_snapshot(ctx,cached,t);return 1;}
  unsigned trace=ctx->texture_build_trace_remaining;
  uint64_t start=trace?ps4glProfileClock():0;
  unsigned uploads=ctx->texture_snapshot_uploads;
  int ok=uncached_texture_snapshot(ctx,source,t);
  if(cordial_resource_event)cordial_resource_event(GL_SNAPSHOT,source->name,source->revision,ok?0:1,NULL,t->allocation_bytes);
  if(trace){
    --ctx->texture_build_trace_remaining;
    fprintf(stderr,"PS4GL_TEXTURE_BUILD remaining=%u name=%u revision=%llu target=%u format=%u width=%d height=%d depth=%u mips=%u mip_bytes=%zu rt=%u min_filter=%u ok=%d uploaded=%u borrowed_view=%u allocation=%zu elapsed_us=%llu\n",
      ctx->texture_build_trace_remaining,source->name,(unsigned long long)source->revision,
      source->target,source->internal_format,source->width,source->height,source->volume_depth,
      source->mip_count,source->mip_bytes,source->render_target,source->min_filter,ok,
      ctx->texture_snapshot_uploads-uploads,t->borrowed_view,t->allocation_bytes,
      (unsigned long long)(ps4glProfileClock()-start));
  }
  return ok;
}
