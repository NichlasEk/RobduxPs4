#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cordial {
// NativeInputInterface needs a complete declaration before the first event.
struct GamepadExports {
    void *connect=nullptr,*disconnect=nullptr,*button=nullptr,*axis=nullptr;
    void *supported_key=nullptr,*supported_motion=nullptr;
    bool complete()const{return connect&&disconnect&&button&&axis&&supported_key&&supported_motion;}
};

struct GamepadEvent {
    enum Kind {Connect,Disconnect,SupportedKey,SupportedMotion,Button,Axis} kind;
    int code=0,value=0;
    float x=0,y=0,z=0;
};

struct GamepadSample {
    uint32_t buttons=0;
    uint8_t lx=128,ly=128,rx=128,ry=128,l2=0,r2=0;
};

// Match Cordial's Android gamepad path (ADR-064). Each stick goes out as a
// single vector, with positive Y upwards. Options and R3 belong to the port.
class NativeGamepad {
    struct Button {uint32_t mask;int code;};
    static constexpr Button buttons[]={
        {0x4000,96},{0x2000,97},{0x8000,99},{0x1000,100}, // Cross, Circle, Square, Triangle
        {0x0400,102},{0x0800,103},{0x0002,106},{0x100000,108} // L1, R1, L3, touchpad as Start
    };
    static constexpr int axes[]={0,1,11,14,15,16,17,18};
    struct Stick {float x=0,y=0;};
    static Stick stick(uint8_t x,uint8_t y){
        const float dx=(int(x)-128)/(x<128?128.f:127.f);
        const float dy=(128-int(y))/(y<128?128.f:127.f);
        const float length=std::sqrt(dx*dx+dy*dy);
        constexpr float deadzone=.18f;
        if(length<=deadzone)return {};
        const float scale=(std::min(length,1.f)-deadzone)/((1.f-deadzone)*length);
        return {dx*scale,dy*scale};
    }
    bool connected_=false;
    uint32_t held_=0;
    Stick left_,right_;
    int hat_x_=0,hat_y_=0;
    uint8_t l2_=0,r2_=0;
public:
    bool connected()const{return connected_;}
    template<class Send> bool update(GamepadSample sample,Send send){
        using E=GamepadEvent;
        if(!connected_){
            if(!send(E{E::Connect}))return false;
            for(auto b:buttons)if(!send(E{E::SupportedKey,b.code}))return false;
            for(int axis:axes)if(!send(E{E::SupportedMotion,axis}))return false;
            connected_=true;
        }
        for(auto b:buttons){
            if(!((held_^sample.buttons)&b.mask))continue;
            if(!send(E{E::Button,b.code,int(bool(sample.buttons&b.mask))}))return false;
            held_^=b.mask;
        }
        auto move=[&](int axis,Stick& last,Stick next){
            if(last.x==next.x&&last.y==next.y)return true;
            if(!send(E{E::Axis,axis,0,next.x,next.y,0}))return false;
            last=next;return true;
        };
        if(!move(0,left_,stick(sample.lx,sample.ly))||!move(11,right_,stick(sample.rx,sample.ry)))return false;
        const int hx=int(bool(sample.buttons&0x20))-int(bool(sample.buttons&0x80));
        const int hy=int(bool(sample.buttons&0x40))-int(bool(sample.buttons&0x10));
        if(hx!=hat_x_&&!send(E{E::Axis,15,0,float(hx),float(hy),float(hx)}))return false;
        hat_x_=hx;
        if(hy!=hat_y_&&!send(E{E::Axis,16,0,float(hx),float(hy),float(-hy)}))return false;
        hat_y_=hy;
        auto trigger=[&](int axis,uint8_t& last,uint8_t next){
            if(last==next)return true;
            if(!send(E{E::Axis,axis,0,0,0,next/255.f}))return false;
            last=next;return true;
        };
        return trigger(17,l2_,sample.l2)&&trigger(18,r2_,sample.r2);
    }
    template<class Send> bool disconnect(Send send){
        if(!connected_)return true;
        if(!update({},send)||!send(GamepadEvent{GamepadEvent::Disconnect}))return false;
        connected_=false;
        return true;
    }
};
}
