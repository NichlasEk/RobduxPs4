// Version 1 draws one glyph in a 1280x720 launcher-owned BGRA framebuffer.
#include <stdint.h>
#ifndef LETTER_B
static const unsigned rows[]={14,17,17,31,17,17,17};
#else
static const unsigned rows[]={30,17,17,30,17,17,30};
#endif
int robdux_draw_v1(uint32_t *pixels,unsigned width,unsigned height){
    if(!pixels || width!=1280 || height!=720)return -1;
    for(unsigned y=0;y<7*22;y++)
        for(unsigned x=0;x<5*22;x++)
            if(rows[y/22] & (16u>>(x/22)))pixels[(y+480)*width+570+x]=0xff56e6ad;
#ifdef LETTER_B
    return 'B';
#else
    return 'A';
#endif
}
