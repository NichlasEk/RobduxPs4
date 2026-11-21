/* Renderbuffer objects shared by the ordinary GLES provider and GPU probes.
 * RGBA uses RGBA8, depth/stencil uses independent D32/S8 storage.
 * RGB uses RGBA8 with a permanent physical alpha of one. */
static PS4GLRenderbuffer* renderbuffer_name(PS4GLContext* ctx,GLuint name){
  if(!name)return NULL;
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)
    if(ctx->renderbuffers[i].name==name && !ctx->renderbuffers[i].deleted)return &ctx->renderbuffers[i];
  return NULL;
}
static void collect_deleted_renderbuffers(PS4GLContext* ctx){
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)if(ctx->renderbuffers[i].deleted){
    int attached=0;
    for(unsigned f=0;f<PS4GL_MAX_FRAMEBUFFERS;++f){
      if(ctx->framebuffers[f].depth_slot==i+1 || ctx->framebuffers[f].stencil_slot==i+1)attached=1;
      for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)if(ctx->framebuffers[f].colors[a].renderbuffer_slot==i+1)attached=1;
    }
    if(attached)continue;
    PS4GLRenderbuffer* r=&ctx->renderbuffers[i];
    if(r->storage.pixels)ctx->renderbuffer_bytes-=(size_t)r->storage.width*r->storage.height*4;
    ps4glBufferFree(r->storage.pixels);*r=(PS4GLRenderbuffer){0};
  }
}
void glGenRenderbuffers(GLsizei count,GLuint* names){
  if(!current)return;
  if(count<0 || (count&&!names)){error(GL_INVALID_VALUE);return;}
  unsigned available=0;
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)available+=!current->renderbuffers[i].name;
  if((unsigned)count>available){error(GL_OUT_OF_MEMORY);return;}
  for(GLsizei n=0;n<count;++n){
    while(current->next_renderbuffer && renderbuffer_name(current,current->next_renderbuffer))++current->next_renderbuffer;
    if(!current->next_renderbuffer){error(GL_OUT_OF_MEMORY);return;}
    for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)if(!current->renderbuffers[i].name){
      current->renderbuffers[i].format=GL_RGBA4;
      names[n]=current->renderbuffers[i].name=current->next_renderbuffer++;break;
    }
  }
}
void glBindRenderbuffer(GLenum target,GLuint name){
  if(!current)return;
  if(target!=GL_RENDERBUFFER){error(GL_INVALID_ENUM);return;}
  if(name){
    PS4GLRenderbuffer* r=renderbuffer_name(current,name);
    if(!r)for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)if(!current->renderbuffers[i].name){
      r=&current->renderbuffers[i];r->name=name;r->format=GL_RGBA4;break;
    }
    if(!r){error(GL_OUT_OF_MEMORY);return;}r->created=GL_TRUE;
  }
  current->renderbuffer=name;
}
GLboolean glIsRenderbuffer(GLuint name){PS4GLRenderbuffer* r=current?renderbuffer_name(current,name):NULL;return r&&r->created;}
void glDeleteRenderbuffers(GLsizei count,const GLuint* names){
  if(!current)return;
  if(count<0 || (count&&!names)){error(GL_INVALID_VALUE);return;}
  for(GLsizei n=0;n<count;++n){
    PS4GLRenderbuffer* r=renderbuffer_name(current,names[n]);if(!r)continue;
    unsigned slot=(unsigned)(r-current->renderbuffers)+1;
    for(unsigned i=0;i<PS4GL_MAX_FRAMEBUFFERS;++i){PS4GLFramebuffer* f=&current->framebuffers[i];
      if(f->name==current->framebuffer || f->name==current->read_framebuffer){
        int attached=f->depth_slot==slot || f->stencil_slot==slot;
        for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)if(f->colors[a].renderbuffer_slot==slot)attached=1;
        if(attached){end_target();
          for(unsigned a=0;a<PS4GL_MAX_DRAW_BUFFERS;++a)if(f->colors[a].renderbuffer_slot==slot)f->colors[a].renderbuffer_slot=0;
          if(f->depth_slot==slot)f->depth_slot=0;if(f->stencil_slot==slot)f->stencil_slot=0;
        }
      }
    }
    if(current->renderbuffer==names[n])current->renderbuffer=0;
    r->deleted=GL_TRUE;
  }
  collect_deleted_renderbuffers(current);
}
void glRenderbufferStorage(GLenum target,GLenum format,GLsizei width,GLsizei height){
  if(!current)return;
  if(target!=GL_RENDERBUFFER){error(GL_INVALID_ENUM);return;}
  if(width<0 || height<0 || width>PS4GL_TEXTURE_LIMIT || height>PS4GL_TEXTURE_LIMIT){error(GL_INVALID_VALUE);return;}
  if(format!=GL_RGB565 && format!=GL_RGBA4 && format!=GL_RGB5_A1 && format!=GL_RGBA8 && format!=GL_DEPTH_COMPONENT16 && format!=GL_DEPTH_COMPONENT32F && format!=GL_STENCIL_INDEX8 && format!=GL_DEPTH24_STENCIL8){error(GL_INVALID_ENUM);return;}
  PS4GLRenderbuffer* r=renderbuffer_name(current,current->renderbuffer);
  if(!r){error(GL_INVALID_OPERATION);return;}
  int depth=format==GL_DEPTH_COMPONENT16 || format==GL_DEPTH_COMPONENT32F || format==GL_STENCIL_INDEX8 || format==GL_DEPTH24_STENCIL8;
  size_t bytes=depth?0:(size_t)width*height*4,old=r->storage.pixels?(size_t)r->storage.width*r->storage.height*4:0;
  if(bytes>PS4GL_TEXTURE_BUDGET-(current->renderbuffer_bytes-old)){error(GL_OUT_OF_MEMORY);return;}
  unsigned char* data=bytes?ps4glBufferAllocZero(bytes):NULL;
  if(bytes&&!data){error(GL_OUT_OF_MEMORY);return;}
  int rgb=format==GL_RGB565;
  if(rgb)for(size_t i=3;i<bytes;i+=4)data[i]=255;
  end_target();ps4glBufferFree(r->storage.pixels);
  r->storage=(PS4GLTexture){.pixels=data,.width=width,.height=height,.internal_format=GL_RGBA8,.rgb_storage=rgb,.cpu_contents_defined=rgb};
  r->format=format;r->depth_storage=0;current->renderbuffer_bytes+=bytes;current->renderbuffer_bytes-=old;
}
void glGetRenderbufferParameteriv(GLenum target,GLenum pname,GLint* value){
  if(!current)return;
  if(target!=GL_RENDERBUFFER){error(GL_INVALID_ENUM);return;}
  PS4GLRenderbuffer* r=renderbuffer_name(current,current->renderbuffer);
  if(!r || !value){error(GL_INVALID_OPERATION);return;}
  switch(pname){
    case 0x8d42:*value=r->storage.width;break;
    case 0x8d43:*value=r->storage.height;break;
    case 0x8d44:*value=r->format;break;
    case 0x8d50:case 0x8d51:case 0x8d52:*value=r->storage.pixels?8:0;break;
    case 0x8d53:*value=r->storage.pixels && !r->storage.rgb_storage?8:0;break;
    case 0x8d54:*value=(ps4glRenderbufferAspects(r)&1) && r->storage.width && r->storage.height?32:0;break;
    case 0x8d55:*value=(ps4glRenderbufferAspects(r)&2) && r->storage.width && r->storage.height?8:0;break;
    default:error(GL_INVALID_ENUM);break;
  }
}
void glFramebufferRenderbuffer(GLenum target,GLenum attachment,GLenum rbtarget,GLuint name){
  if(!current)return;
  if((target!=GL_FRAMEBUFFER && target!=GL_READ_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER) || ((attachment<GL_COLOR_ATTACHMENT0 || attachment>=GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS) && attachment!=GL_DEPTH_ATTACHMENT && attachment!=GL_STENCIL_ATTACHMENT) || rbtarget!=GL_RENDERBUFFER){error(GL_INVALID_ENUM);return;}
  PS4GLFramebuffer* f=framebuffer_name(current,target==GL_READ_FRAMEBUFFER?current->read_framebuffer:current->framebuffer);
  PS4GLRenderbuffer* r=renderbuffer_name(current,name);
  if(!f || (name&&(!r||!r->created))){error(GL_INVALID_OPERATION);return;}
  end_target();unsigned slot=r?(unsigned)(r-current->renderbuffers)+1:0;
  if(attachment==GL_DEPTH_ATTACHMENT)f->depth_slot=slot;
  else if(attachment==GL_STENCIL_ATTACHMENT)f->stencil_slot=slot;
  else {PS4GLColorAttachment* a=&f->colors[attachment-GL_COLOR_ATTACHMENT0];destroy_framebuffer_slice(a);a->texture=0;a->texture_slot=0;a->renderbuffer_slot=slot;}
  collect_deleted_textures(current);collect_deleted_renderbuffers(current);
}
void ps4glDestroyRenderbuffers(PS4GLContext* ctx){
  if(!ctx)return;
  if(ctx->command){if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return;}
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i){ps4glBufferFree(ctx->renderbuffers[i].storage.pixels);ctx->renderbuffers[i]=(PS4GLRenderbuffer){0};}
  ctx->renderbuffer=0;ctx->renderbuffer_bytes=0;
}

unsigned ps4glRenderbufferAspects(const PS4GLRenderbuffer* r){
  return (r->format==GL_DEPTH_COMPONENT16 || r->format==GL_DEPTH_COMPONENT32F)?1:r->format==GL_STENCIL_INDEX8?2:r->format==GL_DEPTH24_STENCIL8?3:0;
}
PS4GLRenderbuffer* ps4glFramebufferDepthObject(PS4GLContext* ctx){
  PS4GLFramebuffer* f=ctx?framebuffer_name(ctx,ctx->framebuffer):NULL;
  unsigned slot=f?(f->depth_slot?f->depth_slot:f->stencil_slot):0;
  return slot?&ctx->renderbuffers[slot-1]:NULL;
}
void glGetFramebufferAttachmentParameteriv(GLenum target,GLenum attachment,GLenum pname,GLint* value){
  if(!current)return;
  if((target!=GL_FRAMEBUFFER && target!=GL_READ_FRAMEBUFFER && target!=GL_DRAW_FRAMEBUFFER) || ((attachment<GL_COLOR_ATTACHMENT0 || attachment>=GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS) && attachment!=GL_DEPTH_ATTACHMENT && attachment!=GL_STENCIL_ATTACHMENT)){error(GL_INVALID_ENUM);return;}
  PS4GLFramebuffer* f=framebuffer_name(current,target==GL_READ_FRAMEBUFFER?current->read_framebuffer:current->framebuffer);
  if(!f || !value){error(GL_INVALID_OPERATION);return;}
  PS4GLColorAttachment* a=attachment>=GL_COLOR_ATTACHMENT0 && attachment<GL_COLOR_ATTACHMENT0+PS4GL_MAX_DRAW_BUFFERS?&f->colors[attachment-GL_COLOR_ATTACHMENT0]:NULL;
  unsigned slot=attachment==GL_DEPTH_ATTACHMENT?f->depth_slot:attachment==GL_STENCIL_ATTACHMENT?f->stencil_slot:a->renderbuffer_slot;
  GLenum type=slot?GL_RENDERBUFFER:a && a->texture_slot?GL_TEXTURE:0;
  if(pname==0x8cd0){*value=type;return;}
  if(!type){error(GL_INVALID_ENUM);return;}
  if(pname==0x8cd1){*value=slot?current->renderbuffers[slot-1].name:a->texture;return;}
  if(type==GL_TEXTURE && pname==0x8cd2){*value=a->slice_level;return;}
  if(type==GL_TEXTURE && pname==0x8cd3){*value=current->textures[a->texture_slot-1].target==GL_TEXTURE_CUBE_MAP?GL_TEXTURE_CUBE_MAP_POSITIVE_X+a->slice_face:0;return;}
  if(type==GL_TEXTURE && pname==0x8cd4){*value=current->textures[a->texture_slot-1].target==GL_TEXTURE_3D?a->slice_face:0;return;}
  error(GL_INVALID_ENUM);
}
