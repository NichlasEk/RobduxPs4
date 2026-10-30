/* Allocate all CPU levels atomically; native uploads reuse the checked mip path.
 * RGB10_A2 retains packed components throughout CPU and native storage. */
void glTexStorage2D(GLenum target,GLsizei levels,GLenum internal,GLsizei width,GLsizei height){
  if(!current)return;
  if(target!=GL_TEXTURE_2D && target!=GL_TEXTURE_CUBE_MAP){error(GL_INVALID_ENUM);return;}
  PS4GLTexture *t=bound_texture(target);if(!t)return;
  if(t->immutable){error(GL_INVALID_OPERATION);return;}
  GLenum compressed=(internal==0x9274 || internal==0x9278)?internal:0;
  if(compressed){if(target!=GL_TEXTURE_2D){error(GL_INVALID_ENUM);return;}internal=GL_RGBA8;}
  if(internal!=GL_R8 && internal!=GL_RG8 && internal!=GL_RGB8 && internal!=GL_RGBA8 && internal!=GL_RGB5_A1 && internal!=GL_RGB10_A2){error(GL_INVALID_ENUM);return;}
  if(internal==GL_RGB10_A2 && target==GL_TEXTURE_2D && levels!=1){error(GL_INVALID_OPERATION);return;}
  if(levels<1 || width<1 || height<1 || width>PS4GL_TEXTURE_LIMIT || height>PS4GL_TEXTURE_LIMIT){error(GL_INVALID_VALUE);return;}
  unsigned faces=target==GL_TEXTURE_CUBE_MAP?6:1;
  if(faces==6 && (width!=height || width>256 || (width&(width-1)))){error(GL_INVALID_VALUE);return;}
  unsigned max_levels=1,w=width,h=height;while(w>1 || h>1){w=w>1?w/2:1;h=h>1?h/2:1;++max_levels;}
  if((unsigned)levels>max_levels){error(GL_INVALID_OPERATION);return;}
  size_t base=(size_t)width*height*4*faces,mips=0;w=width;h=height;
  for(GLsizei i=1;i<levels;++i){w=w>1?w/2:1;h=h>1?h/2:1;mips+=(size_t)w*h*4*faces;}
  size_t old=(size_t)t->width*t->height*4+t->mip_bytes;
  if(base+mips>PS4GL_CPU_TEXTURE_BUDGET-(current->texture_bytes-old) || current->next_texture_revision==UINT64_MAX){
    fprintf(stderr,"PS4GL storage rejected: reason=%s texture=%u format=%x size=%dx%d levels=%d requested=%zu resident=%zu replaced=%zu budget=%u direct=%zu\n",current->next_texture_revision==UINT64_MAX?"revision":"budget",t->name,compressed?compressed:internal,width,height,levels,base+mips,current->texture_bytes,old,(unsigned)PS4GL_CPU_TEXTURE_BUDGET,ps4glBufferDirectBytes());
    error(GL_OUT_OF_MEMORY);return;
  }
  unsigned char *pixels=ps4glBufferAllocZero(base),*chain=mips?ps4glBufferAllocZero(mips):NULL;
  if(!pixels || (mips&&!chain)){
    fprintf(stderr,"PS4GL storage rejected: reason=allocator texture=%u format=%x size=%dx%d levels=%d base=%zu mips=%zu base_ok=%d mips_ok=%d resident=%zu direct=%zu\n",t->name,compressed?compressed:internal,width,height,levels,base,mips,pixels!=NULL,chain!=NULL,current->texture_bytes,ps4glBufferDirectBytes());
    ps4glBufferFree(pixels);ps4glBufferFree(chain);error(GL_OUT_OF_MEMORY);return;
  }
  if(internal!=GL_RGBA8 && internal!=GL_RGB5_A1 && internal!=GL_RGB10_A2){for(size_t i=3;i<base;i+=4)pixels[i]=255;for(size_t i=3;i<mips;i+=4)chain[i]=255;}
  end_target();ps4glBufferFree(t->pixels);ps4glBufferFree(t->mip_pixels);
  t->pixels=pixels;t->mip_pixels=chain;t->width=width;t->height=height*faces;t->cube_faces=faces==6?63:0;t->internal_format=internal;
  t->mip_bytes=mips;t->mip_count=levels;t->mip_width=width;t->mip_height=height*faces;t->mip_internal_format=internal;
  t->immutable=GL_TRUE;t->immutable_levels=levels;t->rgb_storage=internal==GL_RGB8;
  t->render_target=0;t->compressed_storage=compressed!=0;t->compressed_format=compressed;t->cpu_contents_defined=internal==GL_R8 || internal==GL_RG8;
  t->revision=++current->next_texture_revision;current->texture_bytes=current->texture_bytes-old+base+mips;
}
static int texture_parameter(GLenum target,GLenum pname,GLint *value){
  if(!current)return 0;PS4GLTexture *t=bound_texture(target);if(!t)return 0;
  switch(pname){
  case GL_TEXTURE_IMMUTABLE_FORMAT:*value=t->immutable;break;
  case GL_TEXTURE_IMMUTABLE_LEVELS:*value=t->immutable_levels;break;
  case GL_TEXTURE_MIN_FILTER:*value=t->min_filter;break;
  case GL_TEXTURE_MAG_FILTER:*value=t->mag_filter;break;
  case GL_TEXTURE_WRAP_S:*value=t->wrap_s;break;
  case GL_TEXTURE_WRAP_T:*value=t->wrap_t;break;
  case GL_TEXTURE_WRAP_R:*value=t->wrap_r;break;
  default:error(GL_INVALID_ENUM);return 0;
  }return 1;
}
void glGetTexParameteriv(GLenum target,GLenum pname,GLint *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}texture_parameter(target,pname,value);
}
void glGetTexParameterfv(GLenum target,GLenum pname,GLfloat *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}GLint v;if(texture_parameter(target,pname,&v))*value=(GLfloat)v;
}
void glTexParameteriv(GLenum target,GLenum pname,const GLint *value){
  if(!current)return;if(!value){error(GL_INVALID_VALUE);return;}glTexParameteri(target,pname,*value);
}
