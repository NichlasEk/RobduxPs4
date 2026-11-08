#ifndef PS4GL_THIN_UPLOAD_H
#define PS4GL_THIN_UPLOAD_H
#include "gpuaddr.h"
#include <stdint.h>
#include <string.h>

/* A thin display micro tile is 8x8 pixels. Ask the existing OpenGNM oracle
 * for its local permutation and each tile origin, instead of repeating its
 * full address calculation for every texel. Other layouts retain the caller's
 * reference path. No donor sources or tile tables are changed. */
static int ps4glPackThin32Mode(const GpaSurfaceContext* context,unsigned width,
                          unsigned height,unsigned depth,const unsigned char* pixels,
                          void* mapped,size_t capacity,unsigned slice_major){
  if(!context || context->tilemode!=GNM_TM_DISPLAY_1D_THIN ||
     context->bitsperelement!=32 || context->numfragsperpixel!=1 ||
     context->paddeddepth!=1 || !width || !height || !depth || !pixels || !mapped ||
     width>context->paddedwidth || height>context->paddedheight ||
     context->paddedwidth%8 || context->paddedheight%8)return 0;
  if((uint64_t)context->paddedwidth*context->paddedheight>UINT64_MAX/4)return 0;
  const uint64_t slice=(uint64_t)context->paddedwidth*context->paddedheight*4;
  if(!slice || slice>capacity/depth)return 0;
  uint16_t local[64];uint64_t seen=0;
  for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x){
    uint64_t offset=0,bit=0;
    if(sceGpaComputeSurfaceCoord(&offset,&bit,context,x,y,0,0)!=GPA_ERR_OK ||
       bit || offset>=256 || (offset&3) || (seen&(UINT64_C(1)<<(offset/4))))return 0;
    local[y*8+x]=(uint16_t)offset;seen|=UINT64_C(1)<<(offset/4);
  }
  if(local[0])return 0;
  /* Small volume planes can retain every checked tile origin on the stack.
   * Finish each slice before visiting the next instead of touching 64 distant
   * slices per tile. Keep odd edges and unexpected local permutations scalar. */
  unsigned tiles_x=(width+7)/8,tiles_y=(height+7)/8;
  if(slice_major && depth>1 && tiles_x<=1024 && tiles_y<=1024/tiles_x){
    uint64_t origins[1024];unsigned tile=0;int contiguous=1;
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;x+=4)
      for(unsigned j=1;j<4;++j)if(local[y*8+x+j]!=local[y*8+x]+j*4)contiguous=0;
    for(unsigned ty=0;ty<height;ty+=8)for(unsigned tx=0;tx<width;tx+=8){
      uint64_t origin=0,bit=0;
      if(sceGpaComputeSurfaceCoord(&origin,&bit,context,tx,ty,0,0)!=GPA_ERR_OK ||
         bit || origin>slice-256)return -1;
      origins[tile++]=origin;
    }
    for(unsigned z=0;z<depth;++z){
      tile=0;
      for(unsigned ty=0;ty<height;ty+=8)for(unsigned tx=0;tx<width;tx+=8){
        unsigned char* dest=(unsigned char*)mapped+z*slice+origins[tile++];
        const unsigned rows=height-ty<8?height-ty:8,columns=width-tx<8?width-tx:8;
        for(unsigned y=0;y<rows;++y){
          const unsigned char* src=pixels+(((size_t)z*height+ty+y)*width+tx)*4;
          if(contiguous && columns==8){
            memcpy(dest+local[y*8],src,16);memcpy(dest+local[y*8+4],src+16,16);
          }else for(unsigned x=0;x<columns;++x)memcpy(dest+local[y*8+x],src+x*4,4);
        }
      }
    }
    return 1;
  }
  for(unsigned ty=0;ty<height;ty+=8)for(unsigned tx=0;tx<width;tx+=8){
    uint64_t origin=0,bit=0;
    if(sceGpaComputeSurfaceCoord(&origin,&bit,context,tx,ty,0,0)!=GPA_ERR_OK ||
       bit || origin>slice-256)return -1;
    const unsigned rows=height-ty<8?height-ty:8,columns=width-tx<8?width-tx:8;
    for(unsigned z=0;z<depth;++z)for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<columns;++x){
      size_t source=(((size_t)z*height+ty+y)*width+tx+x)*4;
      memcpy((unsigned char*)mapped+z*slice+origin+local[y*8+x],pixels+source,4);
    }
  }
  return 1;
}
static int ps4glPackThin32(const GpaSurfaceContext* context,unsigned width,
                          unsigned height,unsigned depth,const unsigned char* pixels,
                          void* mapped,size_t capacity){
  return ps4glPackThin32Mode(context,width,height,depth,pixels,mapped,capacity,0);
}
#endif
