/* Synchronize GPU-authored bases before reducing their CPU shadow. Lower levels
 * remain independent of later writes until explicitly regenerated. */
void glGenerateMipmap(GLenum target){
  if(!current)return;
  if(target!=GL_TEXTURE_2D && target!=GL_TEXTURE_CUBE_MAP){error(GL_INVALID_ENUM);return;}
  PS4GLTexture* t=bound_texture(target);if(!t)return;
  if(target==GL_TEXTURE_CUBE_MAP && ps4glFramebufferTexture(current)==t->name)end_target();
  int packed=t->internal_format==GL_RGB10_A2;
  if(packed && target!=GL_TEXTURE_CUBE_MAP){error(GL_INVALID_OPERATION);return;}
  unsigned faces=target==GL_TEXTURE_CUBE_MAP?6:1;
  unsigned face_height=t->height/faces;
  if(faces==6 && (t->cube_faces!=63 || face_height!=(unsigned)t->width)){error(GL_INVALID_OPERATION);return;}
  /* 2D reduction includes odd edge texels; the padded cube atlas remains POT-only. */
  if(!t->pixels || t->width<1 || t->height<1 || t->width>PS4GL_TEXTURE_LIMIT || t->height>PS4GL_TEXTURE_LIMIT || t->compressed_storage || (faces==6 && ((t->width&(t->width-1)) || (face_height&(face_height-1))))){error(GL_INVALID_OPERATION);return;}
  if(t->render_target && (!current->sync_texture || !current->sync_texture(current,t))){error(GL_INVALID_OPERATION);return;}
  unsigned limit=t->immutable?t->immutable_levels:PS4GL_MIP_LEVELS;
  unsigned count=1,w=t->width,h=face_height;size_t bytes=0;
  while(count<limit && (w>1 || h>1)){w=w>1?w/2:1;h=h>1?h/2:1;bytes+=(size_t)w*h*4*faces;++count;}
  if(current->next_texture_revision==UINT64_MAX || bytes>PS4GL_CPU_TEXTURE_BUDGET-(current->texture_bytes-t->mip_bytes)){error(GL_OUT_OF_MEMORY);return;}
  unsigned char* chain=bytes?ps4glBufferAlloc(bytes):NULL;
  if(bytes&&!chain){error(GL_OUT_OF_MEMORY);return;}
  const unsigned char* src=t->pixels;unsigned char* dst=chain;w=t->width;h=face_height;
  for(unsigned level=1;level<count;++level){
    unsigned nw=w>1?w/2:1,nh=h>1?h/2:1;
    for(unsigned face=0;face<faces;++face)for(unsigned y=0;y<nh;++y)for(unsigned x=0;x<nw;++x){
      unsigned x0=x*w/nw,x1=(x+1)*w/nw,y0=y*h/nh,y1=(y+1)*h/nh;
      unsigned samples=(x1-x0)*(y1-y0);
      if(packed){
        uint32_t result=0;
        for(unsigned c=0;c<4;++c){
          unsigned sum=0,shift=c*10,mask=c==3?3:1023;
          for(unsigned sy=y0;sy<y1;++sy)for(unsigned sx=x0;sx<x1;++sx){uint32_t v;memcpy(&v,src+((size_t)face*w*h+(size_t)sy*w+sx)*4,4);sum+=(v>>shift)&mask;}
          result|=((sum+samples/2)/samples)<<shift;
        }
        memcpy(dst+((size_t)face*nw*nh+(size_t)y*nw+x)*4,&result,4);
        continue;
      }
      for(unsigned c=0;c<4;++c){
        unsigned sum=0;
        for(unsigned sy=y0;sy<y1;++sy)for(unsigned sx=x0;sx<x1;++sx)sum+=src[((size_t)face*w*h+(size_t)sy*w+sx)*4+c];
        dst[((size_t)face*nw*nh+(size_t)y*nw+x)*4+c]=(unsigned char)((sum+samples/2)/samples);
      }
    }
    src=dst;dst+=(size_t)nw*nh*4*faces;w=nw;h=nh;
  }
  ps4glBufferFree(t->mip_pixels);current->texture_bytes-=t->mip_bytes;current->texture_bytes+=bytes;
  t->mip_pixels=chain;t->mip_bytes=bytes;t->mip_count=count;t->mip_internal_format=t->internal_format;t->mip_width=t->width;t->mip_height=t->height;
  t->revision=++current->next_texture_revision;
}
