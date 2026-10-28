/* Each logical face occupies the middle half of a doubled cell. Replicated
 * edges prevent bilinear/trilinear samples from crossing into adjacent faces,
 * including the final logical 1x1 face (a physical 2x2 cell). */
static int cube_texture_snapshot(PS4GLContext* ctx,const PS4GLTexture* source,PS4GLTextureSnapshot* out){
  if(source->cube_faces!=63 || source->height!=source->width*6 || source->render_target)return 0;
  int mip=source->min_filter>=GL_NEAREST_MIPMAP_NEAREST && source->min_filter<=GL_LINEAR_MIPMAP_LINEAR;
  unsigned count=mip?source->mip_count:1;
  if(!count || count>PS4GL_MIP_LEVELS)return 0;
  size_t bytes=((size_t)source->width*source->height*4+(mip?source->mip_bytes:0))/6*32;
  if(bytes>PS4GL_TEXTURE_BUDGET)return 0;
  unsigned char* packed=ps4glBufferAllocZero(bytes);if(!packed)return 0;
  const unsigned char* levels[PS4GL_MIP_LEVELS]={0};
  unsigned side=source->width;size_t dest_offset=0,src_offset=0;
  for(unsigned level=0;level<count;++level){
    const unsigned char* src=level?source->mip_pixels+src_offset:source->pixels;
    unsigned cell=side*2;levels[level]=packed+dest_offset;
    for(unsigned face=0;face<6;++face)for(unsigned y=0;y<cell;++y)for(unsigned x=0;x<cell;++x){
      int sx=(int)x-(int)(side/2),sy=(int)y-(int)(side/2);
      if(sx<0)sx=0;if(sy<0)sy=0;if(sx>=(int)side)sx=side-1;if(sy>=(int)side)sy=side-1;
      memcpy(packed+dest_offset+(((size_t)(face/4)*cell+y)*(cell*4)+(face%4)*cell+x)*4,
             src+((size_t)face*side*side+(size_t)sy*side+sx)*4,4);
    }
    dest_offset+=(size_t)cell*cell*8*4;
    if(level)src_offset+=(size_t)side*side*6*4;
    side=side>1?side/2:1;
  }
  PS4GLTexture atlas=*source;atlas.target=GL_TEXTURE_2D;atlas.width=source->width*8;atlas.height=source->width*4;
  int ok=dest_offset==bytes && ps4glCreateMipSnapshot(ctx,&atlas,count,levels,out);
  ps4glBufferFree(packed);
  if(ok){texture_snapshot_key(out,source);++ctx->texture_snapshot_uploads;}
  return ok;
}
