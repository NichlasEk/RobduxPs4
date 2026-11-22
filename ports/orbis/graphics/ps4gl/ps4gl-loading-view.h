#pragma once
#include <stdint.h>
#include <stdio.h>

/* Common artwork for the CPU boot screen and the Vulkan loading view. */
typedef void (*PS4GLLoadingRect)(void*,int,int,int,int,unsigned);
static inline unsigned char ps4glLoadingGlyph(char ch,int row) {
    static const unsigned char letters[36][7]={
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
        {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
        {14,17,16,23,17,17,14},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
        {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}
    };
    if(ch>='A'&&ch<='Z')return letters[ch-'A'][row];
    if(ch>='0'&&ch<='9')return letters[ch-'0'+26][row];
    return 0;
}
static inline void ps4glLoadingLabel(PS4GLLoadingRect rect,void* target,int width,int y,
                                     int scale,const char* text,unsigned color) {
    int length=0;
    while(text[length])++length;
    int x=(width-(length*6-1)*scale)/2;
    for(int i=0;i<length;++i,x+=6*scale){
        for(int row=0;row<7;++row){
            unsigned bits=ps4glLoadingGlyph(text[i],row);
            for(int col=0;col<5;){
                if(!(bits&(16u>>col))){++col;continue;}
                int begin=col;
                while(col<5&&(bits&(16u>>col)))++col;
                rect(target,x+begin*scale,y+row*scale,(col-begin)*scale,scale,color);
            }
        }
    }
}
static inline void ps4glLoadingView(PS4GLLoadingRect rect,void* target,int w,int h,
                                    const char* phase,unsigned completed,uint64_t now) {
    if(w<480||h<260)return;
    const int y=h/2,x=w/4,bar=w/2;
    rect(target,0,0,w,h,0x08111e);
    rect(target,x-18,y-100,bar+36,202,0x111e30);
    for(unsigned i=0;i<8;++i){
        unsigned age=(unsigned)(now/125000+8-i)%8;
        unsigned color=age==0?0x6be4ff : age<3?0x2b94b5 : 0x254058;
        rect(target,w/2-63+(int)i*16,y-76,13,4,color);
    }
    ps4glLoadingLabel(rect,target,w,y-53,4,"APOTHIC TECH",0xe4f0fa);
    ps4glLoadingLabel(rect,target,w,y+5,3,phase,0xacc3d6);
    rect(target,x,y+48,bar,5,0x263c52);
    const unsigned travel=(unsigned)bar*4/5;
    unsigned place=(unsigned)(now/6500)%(travel*2);
    if(place>travel)place=travel*2-place;
    rect(target,x+(int)place,y+48,bar-(int)travel,5,0x45c8ec);
    if(completed){
        char label[32];
        snprintf(label,sizeof(label),"%u SHADERS READY",completed);
        ps4glLoadingLabel(rect,target,w,y+69,2,label,0x92b3c9);
    }
}
