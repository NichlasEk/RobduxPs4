#include "runtime/webrtc_audio.h"
#include <cstdio>
int main(){
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-webrtc-audio-probe.log","w");if(!out)return 1;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    const int r=cordial::test_webrtc_audio();
    if(r)std::fprintf(out,"FAIL WebRTC JNI fixture=%d\n",r);
    else {
#ifdef CORDIAL_ORBIS
        std::fprintf(out,"PASS JNI callback to native Orbis audio output; silence only\n");
#endif
        std::fprintf(out,"PASS WebRTC JNI callbacks/PCM/worker/errors/capture unavailable\n");
    }
    if(out!=stdout)std::fclose(out);return r?1:0;
}
