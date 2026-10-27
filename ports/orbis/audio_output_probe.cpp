#include "runtime/audio_output.h"
#include <cstdio>
int main(){
    FILE* report=stdout;
#ifdef CORDIAL_ORBIS
    report=std::fopen("/data/cordial-audio-output-probe.log","w");if(!report)return 1;
#endif
    std::setvbuf(report,nullptr,_IONBF,0);
    int r=cordial::test_audio_output();
    if(r){std::fprintf(report,"FAIL PCM fixture=%d\n",r);return 1;}
    std::fprintf(report,"PASS PCM exact mono/stereo reblocking, padding, errors and ownership\n");
#ifdef CORDIAL_ORBIS
    cordial::AudioOutput stream(cordial::orbis_audio_output_api());
    for(unsigned channels:{1u,2u}){
        r=stream.open(48000,channels);
        if(r<0){std::fprintf(report,"FAIL native audio open=%x\n",r);return 1;}
        int16_t silence[960]={};
        for(int i=0;i<3;++i){r=stream.write(silence,480);if(r<0){std::fprintf(report,"FAIL native audio write=%x\n",r);return 1;}}
        r=stream.drain();if(r<0){std::fprintf(report,"FAIL native audio drain=%x\n",r);return 1;}
        r=stream.close();if(r<0){std::fprintf(report,"FAIL native audio close=%x\n",r);return 1;}
    }
    std::fprintf(report,"PASS native audio mono/stereo open/write/drain/close; silence only, not audible output proof\n");
#endif
    std::fprintf(report,"PASS audio output boundary\n");
    if(report!=stdout)std::fclose(report);return 0;
}
