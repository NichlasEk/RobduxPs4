#include "audio_output.h"
#include <orbis/AudioOut.h>
namespace cordial {
namespace {
int init(){
    const int r=sceAudioOutInit();
    return static_cast<uint32_t>(r)==ORBIS_AUDIO_OUT_ERROR_ALREADY_INIT?0:r;
}
int open(unsigned channels){
    // Main output accepts the system user; no controller/microphone is opened.
    return sceAudioOutOpen(0xff,ORBIS_AUDIO_OUT_PORT_TYPE_MAIN,0,
        AudioOutput::block_frames,48000,channels==1?
        ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_MONO:ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
}
int output(int handle,const int16_t* samples){
    const int r=sceAudioOutOutput(handle,samples);
    if(r<0)return r;
    // Wait for the queued block before reusing its memory or closing the port.
    return sceAudioOutOutput(handle,nullptr);
}
}
AudioOutputApi orbis_audio_output_api(){return {init,open,output,sceAudioOutClose};}
}
