/* Render-pass identities live until program teardown: pipeline variants use
 * their handles as keys. Framebuffer/image generations retain recording pins. */
static VkRenderPass mrt_pass(PS4GLContext* c,const unsigned colors[PS4GL_MAX_DRAW_BUFFERS],unsigned mask,int depth){
  VkFormat formats[PS4GL_MAX_DRAW_BUFFERS]={0};
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(colors[i])formats[i]=c->targets[colors[i]-1].format;
  unsigned slot=128;
  for(unsigned i=0;i<128;++i){PS4GLMrtPass* p=&c->mrt_passes[i];
    if(p->pass && p->draw_mask==mask && p->depth==(unsigned)depth && !memcmp(p->formats,formats,sizeof(formats)))return p->pass;
    if(!p->pass && slot==128)slot=i;
  }
  if(slot==128)return VK_NULL_HANDLE;
  VkAttachmentDescription attachments[PS4GL_MAX_DRAW_BUFFERS+1]={0};
  VkAttachmentReference references[PS4GL_MAX_DRAW_BUFFERS];unsigned count=0;
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i){
    references[i]=(VkAttachmentReference){VK_ATTACHMENT_UNUSED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    if(!colors[i])continue;
    if(mask&(1u<<i))references[i].attachment=count;
    attachments[count++]=(VkAttachmentDescription){.format=formats[i],.samples=VK_SAMPLE_COUNT_1_BIT,
      .loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,
      .initialLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,.finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  }
  VkAttachmentReference depth_ref={count,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  if(depth)attachments[count++]=(VkAttachmentDescription){.format=VK_FORMAT_D32_SFLOAT_S8_UINT,.samples=VK_SAMPLE_COUNT_1_BIT,
    .loadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,
    .stencilLoadOp=VK_ATTACHMENT_LOAD_OP_LOAD,.stencilStoreOp=VK_ATTACHMENT_STORE_OP_STORE,
    .initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL};
  VkSubpassDescription subpass={.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS,
    .colorAttachmentCount=PS4GL_MAX_DRAW_BUFFERS,.pColorAttachments=references,.pDepthStencilAttachment=depth?&depth_ref:NULL};
  VkRenderPassCreateInfo info={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=count,
    .pAttachments=attachments,.subpassCount=1,.pSubpasses=&subpass};
  VkRenderPass pass=VK_NULL_HANDLE;if(vkCreateRenderPass(c->program_device,&info,NULL,&pass)!=VK_SUCCESS)return VK_NULL_HANDLE;
  c->mrt_passes[slot]=(PS4GLMrtPass){.pass=pass,.draw_mask=mask,.depth=depth};
  memcpy(c->mrt_passes[slot].formats,formats,sizeof(formats));return pass;
}
static int prepare_mrt(PS4GLContext* c,VkFramebuffer* out){
  unsigned colors[PS4GL_MAX_DRAW_BUFFERS]={0},first=0;
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i){PS4GLTexture* texture=ps4glFramebufferColorObject(c,i);if(!texture)continue;
    /* A selective clear cannot discard the other attachments' CPU contents. */
    GLboolean discard=c->discard_target_contents;
    c->discard_target_contents=discard && (ps4glDrawBufferMask(c)&(1u<<i)) && (!c->clear_color_selection || c->clear_color_selection==i+1);
    int created=texture->render_target || create_target(c,texture);c->discard_target_contents=discard;
    if(!created || !ps4glMarkTextureWritten(c,texture))return 0;
    colors[i]=texture->render_target;if(!first)first=colors[i];
    target_barrier(c,&c->targets[colors[i]-1],VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
  }
  if(!first)return 0;
  PS4GLRenderTarget* target=&c->targets[first-1];
  PS4GLRenderbuffer* depth=ps4glFramebufferDepthObject(c);unsigned depth_id=0;
  if(depth){if(!depth->depth_storage && !create_depth_store(c,depth))return 0;depth_id=depth->depth_storage;}
  VkImageView depth_view=depth_id?c->depth_stores[depth_id-1].view:target->depth_view;
  VkRenderPass pass=mrt_pass(c,colors,ps4glDrawBufferMask(c),depth_view!=VK_NULL_HANDLE);if(!pass)return 0;
  unsigned slot=PS4GL_MAX_ATTACHMENT_TARGETS;
  for(unsigned i=0;i<PS4GL_MAX_ATTACHMENT_TARGETS;++i){PS4GLAttachmentTarget* a=&c->attachment_targets[i];
    if(a->framebuffer && a->pass==pass && a->color==colors[0] && a->depth==depth_id &&
       !memcmp(a->extra_colors,colors+1,sizeof(a->extra_colors))){slot=i;break;}
  }
  if(slot==PS4GL_MAX_ATTACHMENT_TARGETS){
    for(unsigned i=0;i<PS4GL_MAX_ATTACHMENT_TARGETS;++i)if(!c->attachment_targets[i].framebuffer){slot=i;break;}
    if(slot==PS4GL_MAX_ATTACHMENT_TARGETS)return 0;
    VkImageView views[PS4GL_MAX_DRAW_BUFFERS+1];unsigned count=0;
    for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(colors[i])views[count++]=c->targets[colors[i]-1].view;
    if(depth_view)views[count++]=depth_view;
    VkFramebufferCreateInfo info={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=pass,
      .attachmentCount=count,.pAttachments=views,.width=target->width,.height=target->height,.layers=1};
    VkFramebuffer fb=VK_NULL_HANDLE;if(vkCreateFramebuffer(c->program_device,&info,NULL,&fb)!=VK_SUCCESS)return 0;
    c->attachment_targets[slot]=(PS4GLAttachmentTarget){.color=colors[0],.depth=depth_id,.framebuffer=fb,.pass=pass};
    memcpy(c->attachment_targets[slot].extra_colors,colors+1,sizeof(c->attachment_targets[slot].extra_colors));
  }
  pin_attachment_target(c,slot);*out=c->attachment_targets[slot].framebuffer;
  c->active_pass=pass;c->active_target=first;c->active_color_count=PS4GL_MAX_DRAW_BUFFERS;
  memcpy(c->active_extra_targets,colors+1,sizeof(c->active_extra_targets));
  c->width=target->width;c->height=target->height;return 1;
}
