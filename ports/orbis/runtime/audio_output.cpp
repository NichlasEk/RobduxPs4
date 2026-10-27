#include "audio_output.h"
#include <algorithm>
#include <cstring>
#include <limits>
namespace cordial {
int AudioOutput::open(unsigned rate,unsigned channels){
    if(is_open())return wrong_state;
    if(rate!=48000||(channels!=1&&channels!=2))return invalid;
    int r=api_.init();if(r<0)return r;
    r=api_.open(channels);if(r<0)return r;
    handle_=r;channels_=channels;used_=0;failure_=0;return 0;
}
int AudioOutput::submit(){
    const int r=api_.output(handle_,buffer_.data());
    if(r<0){failure_=r;return r;}
    used_=0;return 0;
}
int AudioOutput::write(const int16_t* samples,size_t frames){
    if(!is_open())return wrong_state;
    if(failure_)return failure_;
    if((!samples&&frames)||frames>std::numeric_limits<size_t>::max()/channels_/sizeof(int16_t))return invalid;
    while(frames){
        const size_t n=std::min(frames,block_frames-used_);
        std::memcpy(buffer_.data()+used_*channels_,samples,n*channels_*sizeof(int16_t));
        samples+=n*channels_;used_+=n;frames-=n;
        if(used_==block_frames){const int r=submit();if(r<0)return r;}
    }
    return 0;
}
int AudioOutput::drain(){
    if(!is_open())return wrong_state;
    if(failure_)return failure_;
    if(!used_)return 0;
    std::fill(buffer_.begin()+used_*channels_,buffer_.begin()+block_frames*channels_,0);
    return submit();
}
int AudioOutput::close(){
    if(!is_open())return 0;
    const int r=api_.close(handle_);if(r<0)return r;
    handle_=-1;used_=0;channels_=0;failure_=0;return 0;
}
}
