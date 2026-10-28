#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace cordial {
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
