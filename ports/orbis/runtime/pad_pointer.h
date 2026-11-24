#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace cordial {
// Translate stick and action transitions to the evdev keys used by NativeGLInterface.
struct GameplayPad {
    unsigned held=0;
    template<class Send> bool keys(uint32_t buttons,uint8_t x,uint8_t y,Send send){
        const int codes[]={17,30,31,32,57,18,42}; // W A S D Space E LeftShift
        const bool pressed[]={y<80,x<80,y>176,x>176,(buttons&(0x8000|0x100000))!=0,
                              (buttons&(0x1000|0x100))!=0,(buttons&0x0002)!=0};
        for(unsigned i=0;i<sizeof(codes)/sizeof(codes[0]);++i){
            const unsigned bit=1u<<i;
            if(pressed[i]==bool(held&bit))continue;
            if(!send(pressed[i],codes[i]))return false;
            held^=bit;
        }
        return true;
    }
    static float look(uint8_t axis){
        const float v=(int(axis)-128)/127.f;
        return (v<-.2f || v>.2f) ? std::clamp(v,-1.f,1.f) : 0.f;
    }
};
// UI pointer adapter, not a claim of Roblox gamepad support. PS4 button bits.
struct PadPointer {
    float x=640,y=397; bool click=false,back=false;
    struct Change {float x,y,dx,dy;bool moved,click_changed,click,back_changed,back;};
    Change update(bool connected,uint32_t buttons,uint8_t sx,uint8_t sy,float seconds){
        const float oldx=x,oldy=y;bool oldclick=click,oldback=back;
        seconds=std::clamp(seconds,0.f,.1f);
        auto axis=[](uint8_t v){float a=(int(v)-128)/127.f;return (a>-.18f&&a<.18f)?0.f:std::clamp(a,-1.f,1.f);};
        if(connected){
            float dx=axis(sx),dy=axis(sy);
            if(buttons&0x20)dx=1;if(buttons&0x80)dx=-1;
            if(buttons&0x40)dy=1;if(buttons&0x10)dy=-1;
            x=std::clamp(x+dx*500*seconds,0.f,1279.f);y=std::clamp(y+dy*500*seconds,0.f,719.f);
        }
        click=connected&&(buttons&0x4000);back=connected&&(buttons&0x2000);
        return {x,y,x-oldx,y-oldy,x!=oldx||y!=oldy,click!=oldclick,click,back!=oldback,back};
    }
};
}
