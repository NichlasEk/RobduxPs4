/* Equal-size colour blit using the tested detile/retile transfer path.
 * No vkCmdBlitImage dependency: the native backend does not implement it. */
static int blit_color_one(PS4GLContext* c,GLint sx,GLint sy,GLint dx,GLint dy,GLsizei width,GLsizei height,unsigned destination){
  if(!c->managed_frame)return 0;
  GLuint draw=c->framebuffer;
  c->framebuffer=c->read_framebuffer;
  int ready=prepare_render_target(c);
  PS4GLTexture* st=ps4glFramebufferColorObject(c,ps4glReadBufferIndex(c));
  unsigned source_target=st?st->render_target:0;
  GLint sw=c->width,sh=c->height;
  VkImage source=source_target?c->targets[source_target-1].image:c->framebuffer?VK_NULL_HANDLE:c->default_image;
  VkFormat sf=source_target?c->targets[source_target-1].format:VK_FORMAT_R8G8B8A8_UNORM;
  unsigned sm=st?ps4glFormatMask(st->internal_format):15;
  end_render_target(c);c->framebuffer=draw;
  if(!ready || !source)return 0;
  if(!prepare_render_target(c))return 0;
  PS4GLTexture* dt=ps4glFramebufferColorObject(c,destination);
  unsigned dest_target=dt?dt->render_target:0;
  GLint dw=c->width,dh=c->height;
  VkImage dest=dest_target?c->targets[dest_target-1].image:c->framebuffer?VK_NULL_HANDLE:c->default_image;
  VkFormat df=dest_target?c->targets[dest_target-1].format:VK_FORMAT_R8G8B8A8_UNORM;
  unsigned dm=dt?ps4glFormatMask(dt->internal_format):15;
  end_render_target(c);
  if(!dest || source==dest || sf!=df || sm!=dm)return 0;
  int64_t lo[2]={0,0},hi[2]={width,height};
  int64_t s[2]={sx,sy},d[2]={dx,dy},sl[2]={sw,sh},dl[2]={dw,dh};
  for(unsigned a=0;a<2;++a){
    if(-s[a]>lo[a])lo[a]=-s[a];if(-d[a]>lo[a])lo[a]=-d[a];
    if(sl[a]-s[a]<hi[a])hi[a]=sl[a]-s[a];if(dl[a]-d[a]<hi[a])hi[a]=dl[a]-d[a];
    if(c->scissor_enabled){
      int64_t begin=(int64_t)c->scissor[a]-d[a],end=begin+c->scissor[a+2];
      if(begin>lo[a])lo[a]=begin;if(end<hi[a])hi[a]=end;
    }
  }
  if(hi[0]<=lo[0] || hi[1]<=lo[1])return 1;
  sx=(GLint)(s[0]+lo[0]);sy=(GLint)(s[1]+lo[1]);dx=(GLint)(d[0]+lo[0]);dy=(GLint)(d[1]+lo[1]);
  width=(GLsizei)(hi[0]-lo[0]);height=(GLsizei)(hi[1]-lo[1]);
  static unsigned transfers;unsigned event=++transfers;
  if(event<=16 || !(event&(event-1)))fprintf(stderr,"BLIT transfer read=%u draw=%u src_target=%u dst_target=%u sx=%d sy=%d dx=%d dy=%d w=%d h=%d\n",c->read_framebuffer,draw,source_target,dest_target,sx,sy,dx,dy,width,height);
  size_t bytes=(size_t)width*height*4;
  if(bytes>PS4GL_UPLOAD_BUDGET)return allocation_failure(c,"blit transfer budget");
  VkBufferImageCopy* rows=ps4glBufferAllocZero((size_t)height*sizeof(*rows));
  void* zero=ps4glBufferAllocZero(bytes);
  if(!rows || !zero){ps4glBufferFree(rows);ps4glBufferFree(zero);return allocation_failure(c,"blit transfer allocation");}
  ready=upload_vertices(c,zero,bytes,0,0);ps4glBufferFree(zero);
  if(!ready){ps4glBufferFree(rows);return 0;}
  PS4GLSnapshot* staging=&c->recording.snapshots[c->recording.snapshot_count-1];
  pin_render_target(c,source_target);pin_render_target(c,dest_target);
  VkImageMemoryBarrier barriers[2];
  for(unsigned i=0;i<2;++i)barriers[i]=(VkImageMemoryBarrier){.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
    .srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
    .dstAccessMask=i?VK_ACCESS_TRANSFER_WRITE_BIT:VK_ACCESS_TRANSFER_READ_BIT,
    .oldLayout=VK_IMAGE_LAYOUT_GENERAL,.newLayout=i?VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .image=i?dest:source,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
  vkCmdPipelineBarrier(c->command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,0,NULL,2,barriers);
  VkBufferImageCopy read={.bufferOffset=staging->offset,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},
    .imageOffset={sx,source_target?sy:sh-sy-height,0},.imageExtent={(uint32_t)width,(uint32_t)height,1}};
  vkCmdCopyImageToBuffer(c->command,source,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,staging->buffer,1,&read);
  VkBufferMemoryBarrier dependency={.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
    .srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT,
    .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
    .buffer=staging->buffer,.offset=staging->offset,.size=bytes};
  vkCmdPipelineBarrier(c->command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,NULL,1,&dependency,0,NULL);
  for(GLsizei row=0;row<height;++row)rows[row]=(VkBufferImageCopy){
    .bufferOffset=staging->offset+(size_t)(source_target?row:height-1-row)*width*4,
    .imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageOffset={dx,dest_target?dy+row:dh-dy-row-1,0},.imageExtent={(uint32_t)width,1,1}};
  vkCmdCopyBufferToImage(c->command,staging->buffer,dest,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,height,rows);
  ps4glBufferFree(rows);
  for(unsigned i=0;i<2;++i){barriers[i].oldLayout=barriers[i].newLayout;barriers[i].newLayout=VK_IMAGE_LAYOUT_GENERAL;
    barriers[i].srcAccessMask=barriers[i].dstAccessMask;barriers[i].dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;}
  vkCmdPipelineBarrier(c->command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,2,barriers);
  return 1;
}
static int blit_color(PS4GLContext* c,GLint sx,GLint sy,GLint dx,GLint dy,GLsizei width,GLsizei height){
  unsigned mask=ps4glDrawBufferMask(c);
  /* Validate every destination before writing the first: a rejected mixed
   * format/feedback blit must not partly modify an MRT framebuffer. */
  GLuint draw=c->framebuffer;c->framebuffer=c->read_framebuffer;
  unsigned source_index=ps4glReadBufferIndex(c);
  PS4GLTexture* source=ps4glFramebufferColorObject(c,source_index);
  c->framebuffer=draw;
  if(source_index>=PS4GL_MAX_DRAW_BUFFERS || (c->read_framebuffer && !source))return 0;
  VkFormat source_format=source?ps4glColorFormat(source->internal_format):VK_FORMAT_R8G8B8A8_UNORM;
  unsigned source_mask=source?ps4glFormatMask(source->internal_format):15;
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(mask&(1u<<i)){
    PS4GLTexture* dest=ps4glFramebufferColorObject(c,i);if(c->framebuffer && !dest)continue;
    if((source && source==dest) || (!c->framebuffer && !c->read_framebuffer) ||
       (dest?ps4glColorFormat(dest->internal_format):VK_FORMAT_R8G8B8A8_UNORM)!=source_format ||
       (dest?ps4glFormatMask(dest->internal_format):15)!=source_mask)return 0;
  }
  for(unsigned i=0;i<PS4GL_MAX_DRAW_BUFFERS;++i)if(mask&(1u<<i)){
    if(c->framebuffer && !ps4glFramebufferColorObject(c,i))continue;
    if(!blit_color_one(c,sx,sy,dx,dy,width,height,i))return 0;
  }
  return 1;
}
