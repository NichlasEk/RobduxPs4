#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace cordial {
// A tap moves one notch. Repeat by elapsed time, not by looper poll count.
struct PadScroll {
    int direction=0;
    float delay=0;

    int update(uint32_t buttons,uint8_t right_y,float seconds){
        const bool up=buttons&0x0400,down=buttons&0x0800; // L1 / R1
        const int axis=128-int(right_y); // Android wheel is positive upwards.
        const int magnitude=std::abs(axis);
        const int sign=(axis>0)-(axis<0);
        const int threshold=sign==direction?28:40;
        const int next=(up||down)?int(up)-int(down):(magnitude>=threshold?sign:0);
        if(next!=direction){
            direction=next;
            delay=.30f;
            return direction;
        }
        if(!next)return 0;
        delay-=std::clamp(seconds,0.f,.1f);
        if(delay>0)return 0;
        const float strength=std::clamp((magnitude-40)/87.f,0.f,1.f);
        delay+=1.f/((up||down)?6.f:3.f+6.f*strength);
        return direction;
    }
};

struct PadNavigation {
    explicit PadNavigation(bool available=false):gamepad_available(available){}
    bool gamepad_available;
    unsigned starts=0;
    bool in_experience=false,cursor=false,r3_down=false;
    bool native=false,options_down=false;
    uint32_t previous=0,blocked=0;
    PadScroll scroll;

    bool playing()const{return (in_experience||native)&&!cursor;}
    bool using_gamepad()const{return native&&!cursor;}
    uint32_t routed_buttons()const{return previous&~blocked;}
    void experience(unsigned count,bool active){
        if(starts==count&&in_experience==active)return;
        // Choose again for each game, even if stop and start arrived together.
        // Home keeps mouse and wheel controls until the player presses Options.
        native=active&&gamepad_available;
        blocked|=previous;
        starts=count;
        in_experience=active;
        cursor=false;
        scroll={};
    }
    int update(bool connected,uint32_t buttons,uint8_t right_y,float seconds){
        if(!connected)buttons=0;
        const bool r3=buttons&0x0004,options=buttons&0x0008;
        if(gamepad_available&&options&&!options_down){
            native=!native;
            cursor=false;
            blocked|=previous;
        }else if((in_experience||native)&&r3&&!r3_down){
            cursor=!cursor;
            blocked|=previous;
        }
        // A held Cross must be released before it can become a click or jump.
        blocked&=buttons;
        previous=buttons;
        r3_down=r3;options_down=options;
        if(!connected||playing()){
            scroll={};
            return 0;
        }
        return scroll.update(routed_buttons(),right_y,seconds);
    }
};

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
