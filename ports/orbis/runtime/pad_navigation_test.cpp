#include "pad_pointer.h"
#include "game_input_seed.h"
#include "native_gamepad.h"
#include <cassert>
#include <cstdio>
#include <vector>

namespace {
constexpr unsigned r3=0x0004,options=0x0008,l1=0x0400,r1=0x0800,cross=0x4000;

int held_steps(int hz,uint8_t y,unsigned buttons=0){
    cordial::PadNavigation pad;
    int total=pad.update(true,buttons,y,0);
    for(int i=0;i<2*hz;++i)total+=pad.update(true,buttons,y,1.f/hz);
    return total;
}

void test_routes(){
    cordial::PadNavigation fallback;
    fallback.experience(1,true);
    assert(!fallback.update(true,options,128,.02f)&&!fallback.native&&fallback.playing());
    cordial::PadNavigation pad(true);
    auto poll=[&](unsigned buttons){return pad.update(true,buttons,128,.02f);};
    poll(0);
    poll(cross);
    poll(cross|options);
    assert(pad.using_gamepad()&&!(pad.routed_buttons()&cross));
    poll(cross|options);
    assert(pad.using_gamepad());
    poll(0);
    poll(cross);
    assert(pad.routed_buttons()==cross);
    pad.experience(1,true);
    poll(cross);
    assert(pad.using_gamepad()&&!pad.routed_buttons());
    poll(0);
    assert(!poll(l1));
    assert(!poll(r3|l1)&&pad.cursor&&!pad.using_gamepad());
    poll(0);
    assert(poll(l1)==1);
    assert(!poll(r3)&&pad.using_gamepad());
    poll(0);
    poll(options);
    assert(pad.playing()&&!pad.native);
    poll(0);
    poll(options);
    pad.experience(1,false);
    poll(options);
    assert(!pad.playing()&&!pad.native&&!pad.cursor);
    poll(0);
    assert(poll(r1)==-1);
    pad.experience(2,true);
    assert(pad.using_gamepad());
    poll(options);
    assert(pad.playing()&&!pad.native);
    pad.experience(3,true);
    assert(pad.using_gamepad());
    poll(0);
    poll(r3);
    assert(pad.cursor);
    pad.experience(3,false);
    assert(!pad.native&&!pad.cursor);
    poll(cross);
    pad.experience(4,true);
    poll(cross);
    assert(pad.using_gamepad()&&!pad.routed_buttons());
    poll(0);
    poll(cross);
    assert(pad.routed_buttons()==cross);
    pad.experience(4,true);
    assert(pad.routed_buttons()==cross);
}

void test_gamepad(){
    using E=cordial::GamepadEvent;
    std::vector<E> events;
    auto send=[&](E e){events.push_back(e);return true;};
    cordial::NativeGamepad gamepad;
    assert(gamepad.disconnect(send)&&events.empty());
    assert(gamepad.update({},send)&&gamepad.connected());
    assert(events.size()==17&&events.front().kind==E::Connect);
    int keys[]={96,97,99,100,102,103,106,108};
    int axes[]={0,1,11,14,15,16,17,18};
    for(unsigned i=0;i<8;++i){
        assert(events[i+1].kind==E::SupportedKey&&events[i+1].code==keys[i]);
        assert(events[i+9].kind==E::SupportedMotion&&events[i+9].code==axes[i]);
    }
    events.clear();
    assert(gamepad.update({r3|options,127,119,132,142},send)&&events.empty());
    cordial::GamepadSample sample{cross|0x10|0x20,128,0,255,128,128,255};
    assert(gamepad.update(sample,send)&&events.size()==7);
    assert(events[0].kind==E::Button&&events[0].code==96&&events[0].value==1);
    for(unsigned i=1;i<7;++i)assert(events[i].kind==E::Axis);
    assert(events[1].code==0&&events[1].x==0&&events[1].y==1);
    assert(events[2].code==11&&events[2].x==1&&events[2].y==0);
    assert(events[3].code==15&&events[3].x==1&&events[3].y==-1&&events[3].z==1);
    assert(events[4].code==16&&events[4].x==1&&events[4].y==-1&&events[4].z==1);
    assert(events[5].code==17&&events[5].z==128/255.f);
    assert(events[6].code==18&&events[6].z==1);
    events.clear();
    assert(gamepad.update(sample,send)&&events.empty());
    assert(gamepad.disconnect(send)&&!gamepad.connected()&&events.size()==8);
    assert(events[0].kind==E::Button&&events[0].code==96&&!events[0].value);
    for(unsigned i=1;i<7;++i)assert(!events[i].x&&!events[i].y&&!events[i].z);
    assert(events[7].kind==E::Disconnect);
    assert(gamepad.disconnect(send)&&events.size()==8);
    events.clear();
    assert(gamepad.update({0,0,255},send)&&events.size()==18);
    assert(events.back().x<-.7f&&events.back().y<-.7f&&events.back().x>-.71f);
    assert(gamepad.update({0,128,200},send)&&events.back().x==0&&events.back().y<0&&events.back().y>-1);
    assert(!gamepad.update({cross},[](E){return false;}));
    assert(gamepad.update({cross,128,200},send)&&events.back().kind==E::Button&&events.back().value==1);
    assert(gamepad.disconnect(send));
}

void test_join_timing(){
    cordial::GameInputSeed seed(8000,30000);
    assert(seed.due(0,1,0)); // Home also reports a load.
    assert(seed.due(1,1,24000));
    assert(!seed.due(1,1,24249));
    assert(seed.due(1,1,24250));
    assert(seed.due(1,1,32750)); // First measured join took nine heartbeats.
    assert(!seed.due(1,1,32751));
    assert(seed.due(1,2,33000,100));
    assert(seed.due(1,2,34000,101));
    assert(seed.due(1,2,42000,110)&&!seed.due(1,2,42250,111));
    assert(!seed.due(1,2,53000));
    assert(seed.due(1,3,147000));
    assert(seed.due(2,3,162000));
    assert(!seed.due(2,3,192250));
    // The failed 1.13 rejoin stayed at the same presentation for 12 seconds.
    assert(seed.due(2,4,194000,200)&&seed.due(2,4,202250,200));
    assert(seed.due(2,4,206000,201)&&!seed.due(2,4,206001,202));
    assert(seed.due(2,4,214000,210)&&!seed.due(2,4,214250,211));
    assert(seed.due(3,5,220000,220)&&!seed.due(3,5,250250,220));
    assert(!seed.due(3,5,260000,221)); // no revival after a stall
    assert(seed.due(4,6,270000,230)&&seed.due(4,6,299000,231));
    assert(!seed.due(4,6,300250,232));
}
}

int main(){
    test_routes();
    test_gamepad();
    test_join_timing();
    cordial::PadNavigation pad;
    for(int y=89;y<=167;++y)assert(!pad.update(true,0,y,.1f));
    assert(pad.update(true,0,168,.01f)==-1);
    assert(!pad.update(true,0,166,.01f));
    assert(!pad.update(true,0,169,.01f)); // noise at the engage threshold
    assert(pad.update(true,0,0,.01f)==1);
    assert(!pad.update(true,0,128,.1f));
    assert(pad.update(true,l1,255,.01f)==1);
    assert(!pad.update(true,l1|r1,255,.01f));
    assert(pad.update(true,r1,0,.01f)==-1);
    assert(!pad.update(false,r1,255,1.f));
    assert(pad.update(true,r1,128,.01f)==-1);
    assert(!pad.update(true,r1,128,20.f)); // no backlog after a stall

    for(int hz:{20,30,60,120,240}){
        const int full=held_steps(hz,0);
        assert(full==17);
        assert(held_steps(hz,255)==-full);
        assert(held_steps(hz,88)==7);
        assert(held_steps(hz,128,r1)==-12);
        assert(held_steps(hz,128)==0);
    }

    // R3 held across a join must not turn a movement request into cursor input.
    assert(!pad.update(true,r3,128,.01f)&&!pad.cursor);
    pad.experience(1,true);
    assert(!pad.update(true,r3,0,.01f)&&pad.playing());
    assert(!pad.update(true,l1,255,.01f)&&pad.playing());
    assert(pad.update(true,r3,255,.01f)==-1&&pad.cursor&&!pad.playing());
    assert(!pad.update(true,r3,255,.01f)&&pad.cursor);
    pad.experience(1,true);
    assert(pad.cursor);
    assert(!pad.update(true,0,128,.01f));
    assert(!pad.update(true,r3,255,.01f)&&pad.playing());
    pad.experience(1,false);
    assert(!pad.playing()&&!pad.cursor);
    assert(pad.update(true,0,255,.01f)==-1);
    pad.experience(2,true);
    assert(!pad.update(true,r3,128,.01f)&&pad.cursor);
    pad.experience(3,true); // stop and rejoin between two pad reads
    assert(!pad.cursor&&pad.playing());
    std::puts("PASS pad navigation, wheel, native axes and buttons, release, cursor, join timing and rejoin");
}
