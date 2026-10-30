#pragma once
#include <cstdint>
namespace cordial {
// Same bounded schedule as input.rs::NewGameSeed: input must reach the new
// game during its startup, not only when a movement key is finally pressed.
// The caller supplies a known pointer and uses the ordinary native callback.
class GameInputSeed {
    unsigned starts_=0,loads_=0,sent_=0,window_ms_;
    uint64_t since_=0;
    bool active_=false;
public:
    explicit GameInputSeed(unsigned window_ms=8000):window_ms_(window_ms){}
    bool due(unsigned starts,unsigned loads,uint64_t now){
        if(starts!=starts_||loads!=loads_){
            starts_=starts;loads_=loads;since_=now;sent_=0;active_=true;
        }
        if(!active_)return false;
        uint64_t elapsed=now>=since_?now-since_:0;
        if(elapsed>=uint64_t(window_ms_)+250)return false;
        unsigned owed=unsigned(elapsed/250)+1;
        if(sent_>=owed)return false;
        sent_=owed;return true;
    }
};
}
