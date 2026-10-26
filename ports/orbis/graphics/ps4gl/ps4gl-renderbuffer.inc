/* Isolated color renderbuffer candidate; not in the shared GLES export table.
 * RGBA formats use real RGBA8 storage (query reports its actual component bits).
 * RGB-only and depth/stencil formats remain explicit errors until integrated. */
static PS4GLRenderbuffer* renderbuffer_name(PS4GLContext* ctx,GLuint name){
  if(!name)return NULL;
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)
    if(ctx->renderbuffers[i].name==name && !ctx->renderbuffers[i].deleted)return &ctx->renderbuffers[i];
  return NULL;
}
static void collect_deleted_renderbuffers(PS4GLContext* ctx){
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i)if(ctx->renderbuffers[i].deleted){
    int attached=0;
    for(unsigned f=0;f<PS4GL_MAX_FRAMEBUFFERS;++f)if(ctx->framebuffers[f].renderbuffer_slot==i+1)attached=1;
    if(attached)continue;
    PS4GLRenderbuffer* r=&ctx->renderbuffers[i];
    ctx->renderbuffer_bytes-=(size_t)r->storage.width*r->storage.height*4;
    free(r->storage.pixels);*r=(PS4GLRenderbuffer){0};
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
      if(f->name==current->framebuffer && f->renderbuffer_slot==slot){end_target();f->renderbuffer_slot=0;}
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
  if(format!=GL_RGBA4 && format!=GL_RGB5_A1 && format!=GL_RGBA8){error(GL_INVALID_ENUM);return;}
  PS4GLRenderbuffer* r=renderbuffer_name(current,current->renderbuffer);
  if(!r){error(GL_INVALID_OPERATION);return;}
  size_t bytes=(size_t)width*height*4,old=(size_t)r->storage.width*r->storage.height*4;
  if(bytes>PS4GL_TEXTURE_BUDGET-(current->renderbuffer_bytes-old)){error(GL_OUT_OF_MEMORY);return;}
  unsigned char* data=bytes?calloc(1,bytes):NULL;
  if(bytes&&!data){error(GL_OUT_OF_MEMORY);return;}
  end_target();free(r->storage.pixels);
  r->storage=(PS4GLTexture){.pixels=data,.width=width,.height=height,.internal_format=GL_RGBA8};
  r->format=format;current->renderbuffer_bytes+=bytes;current->renderbuffer_bytes-=old;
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
    case 0x8d50:case 0x8d51:case 0x8d52:case 0x8d53:*value=r->storage.pixels?8:0;break;
    case 0x8d54:case 0x8d55:*value=0;break;
    default:error(GL_INVALID_ENUM);break;
  }
}
void glFramebufferRenderbuffer(GLenum target,GLenum attachment,GLenum rbtarget,GLuint name){
  if(!current)return;
  if(target!=GL_FRAMEBUFFER || attachment!=GL_COLOR_ATTACHMENT0 || rbtarget!=GL_RENDERBUFFER){error(GL_INVALID_ENUM);return;}
  PS4GLFramebuffer* f=framebuffer_name(current,current->framebuffer);
  PS4GLRenderbuffer* r=renderbuffer_name(current,name);
  if(!f || (name&&(!r||!r->created))){error(GL_INVALID_OPERATION);return;}
  end_target();f->texture=0;f->texture_slot=0;f->renderbuffer_slot=r?(unsigned)(r-current->renderbuffers)+1:0;
  collect_deleted_textures(current);collect_deleted_renderbuffers(current);
}
void ps4glDestroyRenderbuffers(PS4GLContext* ctx){
  if(!ctx)return;
  if(ctx->command){if(!ctx->error)ctx->error=GL_INVALID_OPERATION;return;}
  for(unsigned i=0;i<PS4GL_MAX_RENDERBUFFERS;++i){free(ctx->renderbuffers[i].storage.pixels);ctx->renderbuffers[i]=(PS4GLRenderbuffer){0};}
  ctx->renderbuffer=0;ctx->renderbuffer_bytes=0;
}
