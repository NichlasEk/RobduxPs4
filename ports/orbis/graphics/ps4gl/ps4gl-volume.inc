/* Immutable normalized volumes. CPU slices are stacked vertically so existing
 * ownership/budget accounting includes every slice; native uploads retain Z. */
void glTexStorage3D(GLenum target,GLsizei levels,GLenum internal,GLsizei width,GLsizei height,GLsizei depth){
  if(!current)return;
  if(target!=GL_TEXTURE_3D){error(GL_INVALID_ENUM);return;}
  PS4GLTexture* t=bound_texture(target);if(!t)return;
  if(t->immutable){error(GL_INVALID_OPERATION);return;}
  if(internal!=GL_R8&&internal!=GL_RG8&&internal!=GL_RGB8&&internal!=GL_RGBA8){error(GL_INVALID_ENUM);return;}
  if(levels<1||width<1||height<1||depth<1||width>PS4GL_VOLUME_LIMIT||height>PS4GL_VOLUME_LIMIT||depth>PS4GL_VOLUME_LIMIT){error(GL_INVALID_VALUE);return;}
  unsigned max_levels=1,w=width,h=height,d=depth;
  while(w>1||h>1||d>1){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;++max_levels;}
  if((unsigned)levels>max_levels){error(GL_INVALID_OPERATION);return;}
  size_t base=(size_t)width*height*depth*4,mips=0;w=width;h=height;d=depth;
  for(GLsizei i=1;i<levels;++i){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;mips+=(size_t)w*h*d*4;}
  size_t old=(size_t)t->width*t->height*4+t->mip_bytes;
  if(base+mips>PS4GL_CPU_TEXTURE_BUDGET-(current->texture_bytes-old)||current->next_texture_revision==UINT64_MAX){error(GL_OUT_OF_MEMORY);return;}
  unsigned char* pixels=ps4glBufferAllocZero(base),*chain=mips?ps4glBufferAllocZero(mips):NULL;
  if(!pixels||(mips&&!chain)){ps4glBufferFree(pixels);ps4glBufferFree(chain);error(GL_OUT_OF_MEMORY);return;}
  if(internal!=GL_RGBA8){for(size_t i=3;i<base;i+=4)pixels[i]=255;for(size_t i=3;i<mips;i+=4)chain[i]=255;}
  ps4glBufferFree(t->pixels);ps4glBufferFree(t->mip_pixels);t->pixels=pixels;t->mip_pixels=chain;
  t->width=width;t->height=height*depth;t->volume_depth=depth;t->internal_format=internal;
  t->mip_bytes=mips;t->mip_count=levels;t->mip_width=width;t->mip_height=t->height;t->mip_internal_format=internal;
  t->immutable=GL_TRUE;t->immutable_levels=levels;t->rgb_storage=internal==GL_RGB8;t->cpu_contents_defined=GL_FALSE;
  t->revision=++current->next_texture_revision;current->texture_bytes=current->texture_bytes-old+base+mips;
}
void glTexSubImage3D(GLenum target,GLint level,GLint x,GLint y,GLint z,GLsizei width,GLsizei height,GLsizei depth,GLenum format,GLenum type,const void* pixels){
  if(!current)return;
  if(target!=GL_TEXTURE_3D){error(GL_INVALID_ENUM);return;}
  PS4GLTexture* t=bound_texture(target);if(!t)return;
  if(!t->immutable||!t->volume_depth){error(GL_INVALID_OPERATION);return;}
  if(level<0||(unsigned)level>=t->immutable_levels){error(GL_INVALID_VALUE);return;}
  unsigned bpp=texture_pixel_bytes(format,type);if(!bpp)return;
  if(type!=GL_UNSIGNED_BYTE||format!=(t->internal_format==GL_R8?GL_RED:t->internal_format==GL_RG8?GL_RG:t->internal_format==GL_RGB8?GL_RGB:GL_RGBA)){error(GL_INVALID_OPERATION);return;}
  unsigned w=t->width,h=t->height/t->volume_depth,d=t->volume_depth;size_t offset=0;
  for(GLint i=1;i<=level;++i){w=w>1?w/2:1;h=h>1?h/2:1;d=d>1?d/2:1;if(i<level)offset+=(size_t)w*h*d*4;}
  if(x<0||y<0||z<0||width<0||height<0||depth<0||(unsigned)x>w||(unsigned)y>h||(unsigned)z>d||(unsigned)width>w-(unsigned)x||(unsigned)height>h-(unsigned)y||(unsigned)depth>d-(unsigned)z){error(GL_INVALID_VALUE);return;}
  if(!width||!height||!depth)return;
  if(!pixels){error(GL_INVALID_OPERATION);return;}
  if(ps4glFramebufferTexture(current)==t->name && !end_target())return;
  if(current->next_texture_revision==UINT64_MAX){error(GL_OUT_OF_MEMORY);return;}
  size_t stride=((size_t)width*bpp+current->unpack_alignment-1)&~(size_t)(current->unpack_alignment-1);
  unsigned char* dst=level?t->mip_pixels+offset:t->pixels;
  for(GLsizei slice=0;slice<depth;++slice)texture_copy(dst+(((size_t)(z+slice)*h+y)*w+x)*4,(size_t)w*4,(const char*)pixels+(size_t)slice*height*stride,width,height,bpp,format,t->internal_format);
  t->revision=++current->next_texture_revision;if(!level)t->cpu_contents_defined=GL_TRUE;
}
