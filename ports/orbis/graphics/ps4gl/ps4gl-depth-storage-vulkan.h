/* Independent renderbuffer depth/stencil images, retained across color changes.
 * Old generations survive until both GL references and recording pins are gone. */
static void destroy_depth_store(PS4GLContext* c,PS4GLDepthStore* s){
  if(s->view)vkDestroyImageView(c->program_device,s->view,NULL);
  if(s->image)vkDestroyImage(c->program_device,s->image,NULL);
  if(s->memory)vkFreeMemory(c->program_device,s->memory,NULL);
  *s=(PS4GLDepthStore){0};
}
static void collect_depth_stores(PS4GLContext* c,int all){
  for(unsigned i=0;i<PS4GL_MAX_DEPTH_STORES;++i)if(c->depth_stores[i].image){
    int keep=c->depth_refs[i]!=0;
    if(!all)for(unsigned j=0;j<PS4GL_MAX_RENDERBUFFERS;++j)if(c->renderbuffers[j].depth_storage==i+1)keep=1;
    if(!keep){c->target_bytes-=c->depth_stores[i].bytes;destroy_depth_store(c,&c->depth_stores[i]);}
  }
  if(all)for(unsigned j=0;j<PS4GL_MAX_RENDERBUFFERS;++j)c->renderbuffers[j].depth_storage=0;
}
static int create_depth_store(PS4GLContext* c,PS4GLRenderbuffer* r){
  unsigned slot;for(slot=0;slot<PS4GL_MAX_DEPTH_STORES;++slot)if(!c->depth_stores[slot].image)break;
  if(slot==PS4GL_MAX_DEPTH_STORES)return 0;
  PS4GLDepthStore s={0};
  VkImageCreateInfo ci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,
    .format=VK_FORMAT_D32_SFLOAT_S8_UINT,.extent={(uint32_t)r->storage.width,(uint32_t)r->storage.height,1},
    .mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,.tiling=VK_IMAGE_TILING_OPTIMAL,
    .usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT};
  if(vkCreateImage(c->program_device,&ci,NULL,&s.image)!=VK_SUCCESS)goto fail;
  VkMemoryRequirements req;vkGetImageMemoryRequirements(c->program_device,s.image,&req);
  if(req.size>PS4GL_TEXTURE_BUDGET-c->target_bytes)goto fail;
  VkPhysicalDeviceMemoryProperties properties;vkGetPhysicalDeviceMemoryProperties(c->physical,&properties);
  unsigned type;for(type=0;type<properties.memoryTypeCount;++type)
    if((req.memoryTypeBits&(1u<<type)) && (properties.memoryTypes[type].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))break;
  if(type==properties.memoryTypeCount)goto fail;
  VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=type};
  if(vkAllocateMemory(c->program_device,&ai,NULL,&s.memory)!=VK_SUCCESS || vkBindImageMemory(c->program_device,s.image,s.memory,0)!=VK_SUCCESS)goto fail;
  VkImageViewCreateInfo vi={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=s.image,.viewType=VK_IMAGE_VIEW_TYPE_2D,
    .format=ci.format,.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1}};
  if(vkCreateImageView(c->program_device,&vi,NULL,&s.view)!=VK_SUCCESS)goto fail;
  s.bytes=req.size;c->depth_stores[slot]=s;c->target_bytes+=s.bytes;r->depth_storage=slot+1;
  pin_depth_store(c,slot+1); /* The barrier survives a later framebuffer failure. */
  VkImageMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
    .dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
    .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=s.image,.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1}};
  vkCmdPipelineBarrier(c->command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&barrier);
  return 1;
fail:destroy_depth_store(c,&s);return 0;
}
static VkFramebuffer attachment_framebuffer(PS4GLContext* c,unsigned color,unsigned depth){
  for(unsigned i=0;i<PS4GL_MAX_ATTACHMENT_TARGETS;++i){PS4GLAttachmentTarget* t=&c->attachment_targets[i];
    if(t->framebuffer && t->color==color && t->depth==depth){pin_attachment_target(c,i);return t->framebuffer;}
  }
  unsigned slot;for(slot=0;slot<PS4GL_MAX_ATTACHMENT_TARGETS;++slot)if(!c->attachment_targets[slot].framebuffer)break;
  if(slot==PS4GL_MAX_ATTACHMENT_TARGETS)return VK_NULL_HANDLE;
  PS4GLRenderTarget* target=&c->targets[color-1];
  VkImageView views[]={target->view,c->depth_stores[depth-1].view};VkFramebuffer fb=VK_NULL_HANDLE;
  VkFramebufferCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=*target_pass(c,1,target->format),
    .attachmentCount=2,.pAttachments=views,.width=target->width,.height=target->height,.layers=1};
  if(vkCreateFramebuffer(c->program_device,&fi,NULL,&fb)!=VK_SUCCESS)return VK_NULL_HANDLE;
  c->attachment_targets[slot]=(PS4GLAttachmentTarget){color,depth,fb};pin_attachment_target(c,slot);return fb;
}
