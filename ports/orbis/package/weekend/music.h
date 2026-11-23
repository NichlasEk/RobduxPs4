#pragma once
#include "../../runtime/audio_output.h"
#include <array>
#include <atomic>
#include <cstdio>
#include <thread>

namespace robdux_menu {
class Music {
    std::atomic<bool> stop_{false};
    std::thread worker_;
public:
    ~Music(){stop();}
    void stop(){
        stop_.store(true);
        if(worker_.joinable())worker_.join();
    }
    void start(FILE* log){
        stop();
        stop_.store(false);
        try {
            worker_=std::thread([this,log]{
                FILE* file=std::fopen("/app0/weekend/menu.pcm","rb");
                if(!file){std::fprintf(log,"MENU music file unavailable\n");return;}
                cordial::AudioOutput audio(cordial::orbis_audio_output_api());
                int result=audio.open(48000,2);
                std::array<int16_t,cordial::AudioOutput::block_frames*2> samples{};
                while(!result&&!stop_.load()) {
                    size_t count=std::fread(samples.data(),sizeof(int16_t)*2,cordial::AudioOutput::block_frames,file);
                    if(!count){
                        if(std::ferror(file)||std::fseek(file,0,SEEK_SET))break;
                        count=std::fread(samples.data(),sizeof(int16_t)*2,cordial::AudioOutput::block_frames,file);
                        if(!count)break;
                    }
                    result=audio.write(samples.data(),count);
                }
                audio.close();
                std::fclose(file);
                if(result)std::fprintf(log,"MENU music error=%d\n",result);
            });
        }catch(...){std::fprintf(log,"MENU music thread unavailable\n");}
    }
};
}
