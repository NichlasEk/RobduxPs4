/* Native tiled mip upload. Address calculation follows the MIT-licensed
 * Doom3-Ps4 static mip helper; see ../MIPMAPS.md for provenance and limits.
 * The caller owns cleanup on failure and must supply a fresh, unused snapshot. */
#include "ps4gl.h"
#include "vk_ps4_internal.h"
#include "gpuaddr.h"
#include "ps4gl-thin-upload.h"
#include <string.h>
#include <stdio.h>

static int pack_levels(VkImage image,unsigned levels,const unsigned char*const* pixels,
                       void* mapped,size_t capacity){
  VkPs4Image* img=(VkPs4Image*)image;
  GpaTextureInfo info=sceGnmTexBuildInfo(&img->gnm_texture);
  uint64_t end=0;
  memset(mapped,0,capacity);
  for(unsigned mip=0;mip<levels;++mip){
    uint64_t size=0,base=0;
    GpaTilingParams tp={0};GpaSurfaceContext context={0};
    int volume=img->create_info.imageType==VK_IMAGE_TYPE_3D;
    if(!pixels[mip] || sceGpaTpInit(&tp,&info,mip,0)!=GPA_ERR_OK)return 0;
    if(volume){
      if(info.tm!=GNM_TM_DISPLAY_1D_THIN)return 0;
      /* The donor offset helper keeps base depth at every mip. Use the
       * correctly reduced TpInit depth and the same packed chain as GNM. */
      GpaSurfaceInfo level={0};if(sceGpaComputeSurfaceInfo(&level,&tp)!=GPA_ERR_OK)return 0;
      size=level.surfacesize;base=end;
    }else if(sceGpaComputeSurfaceSizeOffset(&size,&base,&info,mip,0)!=GPA_ERR_OK)return 0;
    if(size<4 || base<end || base>capacity || size>capacity-base ||
       sceGpaInitSurfaceContext(&context,size,&tp)!=GPA_ERR_OK)return 0;
    /* TpInit retains the tile table's original array mode, while SurfaceInfo
     * can downgrade a small mip to micro tiling. Address with that resolved mode. */
    GpaSurfaceInfo surface={0};
    if(sceGpaComputeSurfaceInfo(&surface,&tp)!=GPA_ERR_OK)return 0;
    tp.tilemode=surface.tilemode;
    if(sceGpaInitSurfaceContext(&context,size,&tp)!=GPA_ERR_OK)return 0;
    unsigned w=img->create_info.extent.width>>mip,h=img->create_info.extent.height>>mip;
    unsigned d=img->create_info.extent.depth>>mip;
    if(!w)w=1;if(!h)h=1;if(!d)d=1;
    /* Donor coordinate helper uses padded depth as sample count. Volume
     * uploads address independent thin slices and add their Z stride below. */
    GpaSurfaceContext address=context;
    if(volume)address.paddeddepth=1;
    int packed=ps4glPackThin32(&address,w,h,d,pixels[mip],(char*)mapped+base,size);
    if(packed<0)return 0;
    if(packed){end=base+size;continue;}
    for(unsigned z=0;z<d;++z)for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
      uint64_t offset=0,bit=0;
      GpaError result=sceGpaComputeSurfaceCoord(&offset,&bit,&address,x,y,0,0);
      if(volume)offset+=(uint64_t)z*context.paddedwidth*context.paddedheight*4;
      if(result!=GPA_ERR_OK || bit || offset>size-4){fprintf(stderr,"MIP address rejected level=%u xy=%u,%u size=%llu offset=%llu bit=%llu result=%d\n",mip,x,y,(unsigned long long)size,(unsigned long long)offset,(unsigned long long)bit,result);return 0;}
      memcpy((char*)mapped+base+offset,pixels[mip]+(((size_t)z*h+y)*w+x)*4,4);
    }
    end=base+size;
  }
  return 1;
}
int ps4glCreateMipSnapshot(PS4GLContext* ctx,const PS4GLTexture* source,unsigned levels,
                           const unsigned char*const* pixels,PS4GLTextureSnapshot* t){
  if(!ctx || !source || !pixels || !t || t->image || t->memory || t->view || t->sampler ||
     source->width<1 || source->height<1 || source->width>PS4GL_TEXTURE_LIMIT || source->height>PS4GL_TEXTURE_LIMIT ||
     (source->target!=GL_TEXTURE_2D && source->target!=GL_TEXTURE_3D) || source->render_target || !levels || levels>PS4GL_MIP_LEVELS)do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  unsigned depth=source->target==GL_TEXTURE_3D?source->volume_depth:1;
  if(!depth || depth>PS4GL_VOLUME_LIMIT)return 0;
  unsigned max_levels=1,w=source->width,h=source->height,d=depth;
  while(w>1 || h>1 || d>1){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;++max_levels;}
  if(levels>max_levels)do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  for(unsigned i=0;i<levels;++i)if(!pixels[i])do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  VkDevice device=ctx->program_device;
  VkImageCreateInfo ci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=source->target==GL_TEXTURE_3D?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D,
    .format=ps4glColorFormat(source->internal_format),.extent={(uint32_t)source->width,(uint32_t)source->height,depth},
    .mipLevels=levels,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,
    .usage=VK_IMAGE_USAGE_SAMPLED_BIT,.initialLayout=VK_IMAGE_LAYOUT_PREINITIALIZED};
  if(vkCreateImage(device,&ci,NULL,&t->image)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  /* Use micro tiling for the whole chain. Apart from avoiding a tile-mode
   * transition, this keeps rectangular cube atlases spatially correct in the
   * emulator: its macro detiler does not downgrade addressing for small mips. */
  VkPs4Image* native=(VkPs4Image*)t->image;
  GpaTextureInfo original=sceGnmTexBuildInfo(&native->gnm_texture);
  if(source->target==GL_TEXTURE_3D){
    GnmTextureCreateInfo volume={.format=original.fmt,.texturetype=GNM_TEXTURE_3D,
      .width=source->width,.height=source->height,.depth=depth,.nummiplevels=levels,
      .numslices=1,.numfragments=1,.tilemodehint=GNM_TM_DISPLAY_1D_THIN,.mingpumode=original.mingpumode};
    if(sceGnmCreateTexture(&native->gnm_texture,&volume)!=GNM_ERROR_OK)return 0;
  }
  if(source->target!=GL_TEXTURE_3D && sceGnmTexCreate2d(&native->gnm_texture,NULL,original.fmt,source->width,source->height,levels,
      GNM_TM_DISPLAY_1D_THIN,original.mingpumode,NULL,NULL)!=GNM_ERROR_OK)return 0;
  VkMemoryRequirements req; vkGetImageMemoryRequirements(device,t->image,&req);
  if(!req.size || req.size>32u*1024u*1024u)return 0;
  VkPhysicalDeviceMemoryProperties properties; vkGetPhysicalDeviceMemoryProperties(ctx->physical,&properties);
  uint32_t type=UINT32_MAX;
  for(uint32_t i=0;i<properties.memoryTypeCount;++i) if((req.memoryTypeBits&(1u<<i)) &&
      (properties.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) { type=i; break; }
  if(type==UINT32_MAX) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
  if(vkAllocateMemory(device,&ai,NULL,&t->memory)!=VK_SUCCESS || vkBindImageMemory(device,t->image,t->memory,0)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  t->allocation_bytes=(size_t)req.size;
  void *mapped;
  if(vkMapMemory(device,t->memory,0,VK_WHOLE_SIZE,0,&mapped)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  int packed=pack_levels(t->image,levels,pixels,mapped,(size_t)req.size);
  vkUnmapMemory(device,t->memory);
  if(!packed)do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  VkImageViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=t->image,
    .viewType=source->target==GL_TEXTURE_3D?VK_IMAGE_VIEW_TYPE_3D:VK_IMAGE_VIEW_TYPE_2D,.format=ps4glColorFormat(source->internal_format),.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1}};
  if(vkCreateImageView(device,&vi,NULL,&t->view)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);

  VkSamplerCreateInfo si={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
    .minFilter=(source->min_filter==GL_LINEAR || source->min_filter==GL_LINEAR_MIPMAP_NEAREST || source->min_filter==GL_LINEAR_MIPMAP_LINEAR) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
    .magFilter=source->mag_filter==GL_LINEAR ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
    .mipmapMode=(source->min_filter==GL_NEAREST_MIPMAP_LINEAR || source->min_filter==GL_LINEAR_MIPMAP_LINEAR)?VK_SAMPLER_MIPMAP_MODE_LINEAR:VK_SAMPLER_MIPMAP_MODE_NEAREST,.maxLod=(float)(levels-1),
    .addressModeU=source->wrap_s==GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    .addressModeV=source->wrap_t==GL_REPEAT ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    .addressModeW=source->wrap_r==GL_REPEAT?VK_SAMPLER_ADDRESS_MODE_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
  if(vkCreateSampler(device,&si,NULL,&t->sampler)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  VkCommandPool pool=VK_NULL_HANDLE; VkFence fence=VK_NULL_HANDLE; int ok=0;
  VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=0};
  if(vkCreateCommandPool(device,&pc,NULL,&pool)!=VK_SUCCESS) do{fprintf(stderr,"MIP upload failed line %d\n",__LINE__);return 0;}while(0);
  VkCommandBuffer command;
  VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
  if(vkAllocateCommandBuffers(device,&ca,&command)!=VK_SUCCESS) goto done;
  VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  if(vkBeginCommandBuffer(command,&begin)!=VK_SUCCESS) goto done;
  VkImageMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT,
    .dstAccessMask=VK_ACCESS_SHADER_READ_BIT,.oldLayout=VK_IMAGE_LAYOUT_PREINITIALIZED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=t->image,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1}};
  vkCmdPipelineBarrier(command,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,NULL,0,NULL,1,&barrier);
  if(vkEndCommandBuffer(command)!=VK_SUCCESS) goto done;
  VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  if(vkCreateFence(device,&fc,NULL,&fence)!=VK_SUCCESS) goto done;
  VkQueue queue; vkGetDeviceQueue(device,0,0,&queue);
  VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&command};
  if(vkQueueSubmit(queue,1,&submit,fence)!=VK_SUCCESS) goto done;
  /* No timeout cleanup of resources that could still be in flight. */
  ok=vkWaitForFences(device,1,&fence,VK_TRUE,UINT64_MAX)==VK_SUCCESS;
  if(!ok) vkDeviceWaitIdle(device);
done:
  if(fence) vkDestroyFence(device,fence,NULL);
  vkDestroyCommandPool(device,pool,NULL);
  if(ok) {
    t->source_name=source->name;t->source_revision=source->revision;
    t->min_filter=source->min_filter;t->mag_filter=source->mag_filter;
    t->wrap_s=source->wrap_s;t->wrap_t=source->wrap_t;t->wrap_r=source->wrap_r;
  }
  return ok;
}
