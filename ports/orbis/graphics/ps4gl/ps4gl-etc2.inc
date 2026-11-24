/* Expand only the linear ETC2 RGB/EAC-alpha formats observed in the client.
 * The pinned detex block decoder handles individual, differential, T, H and
 * planar modes. Keep compressed identity separate from native RGBA8 backing. */
#include "../third_party/detex/detex.h"
static int etc2_decode(GLenum format,unsigned width,unsigned height,const void* data,unsigned char* pixels){
  PS4GL_PROFILE(current?&current->timing:NULL,PS4GL_TIME_TEXTURE_DECODE);
  unsigned stride=format==0x9278?16:8;
  const unsigned char* source=data;
  for(unsigned by=0;by<height;by+=4)for(unsigned bx=0;bx<width;bx+=4,source+=stride){
    uint32_t block[16];
    int ok=format==0x9278?detexDecompressBlockETC2_EAC(source,DETEX_MODE_MASK_ALL,0,(uint8_t*)block):
      detexDecompressBlockETC2(source,DETEX_MODE_MASK_ALL,0,(uint8_t*)block);
    if(!ok)return 0;
    unsigned columns=width-bx<4?width-bx:4,rows=height-by<4?height-by:4;
    for(unsigned y=0;y<rows;++y)memcpy(pixels+((size_t)(by+y)*width+bx)*4,block+y*4,columns*4);
  }
  return 1;
}
static void etc2_sub_image(GLenum target,GLint level,GLint x,GLint y,GLsizei width,GLsizei height,GLenum format,GLsizei size,const void* data){
  if(target!=GL_TEXTURE_2D){error(GL_INVALID_ENUM);return;}
  PS4GLTexture* t=bound_texture(target);if(!t)return;
  if(!t->pixels || !t->compressed_storage || t->compressed_format!=format || t->render_target){error(GL_INVALID_OPERATION);return;}
  if(level<0 || (level && (!t->immutable || (unsigned)level>=t->immutable_levels))){error(GL_INVALID_VALUE);return;}
  unsigned w=t->width,h=t->height;size_t offset=0;
  for(GLint i=1;i<=level;++i){w=w>1?w/2:1;h=h>1?h/2:1;if(i<level)offset+=(size_t)w*h*4;}
  if(x<0 || y<0 || width<0 || height<0 || size<0 || (unsigned)x>w || (unsigned)y>h || (unsigned)width>w-(unsigned)x || (unsigned)height>h-(unsigned)y){error(GL_INVALID_VALUE);return;}
  if((x&3) || (y&3) || ((width&3) && (unsigned)width!=w-(unsigned)x) || ((height&3) && (unsigned)height!=h-(unsigned)y)){error(GL_INVALID_OPERATION);return;}
  size_t required=((size_t)width+3)/4*(((size_t)height+3)/4)*(format==0x9278?16:8);
  if((size_t)size!=required || (required && !data)){error(GL_INVALID_VALUE);return;}
  if(!width || !height)return;
  if(current->next_texture_revision==UINT64_MAX){error(GL_OUT_OF_MEMORY);return;}
  unsigned char* pixels=ps4glBufferAlloc((size_t)width*height*4);if(!pixels){error(GL_OUT_OF_MEMORY);return;}
  /* No partially decoded texture or revision change on rejected input. */
  if(!etc2_decode(format,width,height,data,pixels)){if(cordial_resource_event)cordial_resource_event(GL_DECODE,t->name,t->revision,GL_INVALID_VALUE,data,size);ps4glBufferFree(pixels);error(GL_INVALID_VALUE);return;}
  unsigned char* destination=level?t->mip_pixels+offset:t->pixels;
  for(GLsizei row=0;row<height;++row)memcpy(destination+((size_t)(y+row)*w+x)*4,pixels+(size_t)row*width*4,(size_t)width*4);
  t->revision=++current->next_texture_revision;if(!level)t->cpu_contents_defined=GL_TRUE;
  if(cordial_resource_event)cordial_resource_event(GL_DECODE,t->name,t->revision,0,data,size);
  ps4glBufferFree(pixels);
}
