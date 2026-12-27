#pragma once
#include <cstdint>
namespace cordial {
// As in Cordial's NewGameSeed, tell a new game about the existing pointer
// while it loads. A longer loading window also covers slow PS4 presentations.
class GameInputSeed {
    unsigned starts_=0,loads_=0,sent_=0,window_ms_,loading_ms_;
    unsigned at_load_=0;
    uint64_t since_=0,end_ms_=0;
    bool active_=false,waiting_for_frame_=false;
public:
    explicit GameInputSeed(unsigned window_ms=8000,unsigned loading_ms=0)
        :window_ms_(window_ms),loading_ms_(loading_ms?loading_ms:window_ms){}
    bool due(unsigned starts,unsigned loads,uint64_t now,unsigned presentations=0){
        if(starts!=starts_||loads!=loads_){
            const bool loading=starts!=starts_&&loads==loads_;
            waiting_for_frame_=starts&&!loading&&loading_ms_>window_ms_;
            at_load_=presentations;
            end_ms_=(loading||waiting_for_frame_)?loading_ms_:window_ms_;
            starts_=starts;loads_=loads;since_=now;sent_=0;active_=true;
        }
        if(!active_)return false;
        uint64_t elapsed=now>=since_?now-since_:0;
        if(elapsed>=end_ms_+250)return false;
        // onGameLoaded can precede the next frame by more than eight seconds.
        // Keep the original cap even when no frame arrives.
        if(waiting_for_frame_&&presentations!=at_load_){
            waiting_for_frame_=false;
            if(elapsed+window_ms_<end_ms_)end_ms_=elapsed+window_ms_;
        }
        unsigned owed=unsigned(elapsed/250)+1;
        if(sent_>=owed)return false;
        sent_=owed;return true;
    }
};
}
