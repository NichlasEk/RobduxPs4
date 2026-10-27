#include "audio_output.h"
#include <vector>
#include <limits>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
namespace {
struct Fixture {
    int init_error=0,open_error=0,output_error=0,close_error=0;
    int inits=0,opens=0,outputs=0,closes=0;
    unsigned channels=0;
    std::vector<int16_t> pcm;
} f;
int init(){++f.inits;return f.init_error;}
int open(unsigned channels){++f.opens;f.channels=channels;return f.open_error?f.open_error:42;}
int output(int handle,const int16_t* p){
    if(handle!=42)return -99;
    ++f.outputs;if(f.output_error)return f.output_error;
    f.pcm.insert(f.pcm.end(),p,p+AudioOutput::block_frames*f.channels);return 0;
}
int close(int handle){if(handle!=42)return -99;++f.closes;return f.close_error;}
AudioOutputApi api(){return {init,open,output,close};}
}
int test_audio_output(){
    for(unsigned channels:{1u,2u}){
        f={};AudioOutput stream(api());
        CHECK(stream.write(nullptr,0)==AudioOutput::wrong_state);
        CHECK(stream.open(44100,channels)==AudioOutput::invalid&&f.inits==0);
        CHECK(stream.open(48000,3)==AudioOutput::invalid&&f.inits==0);
        CHECK(stream.open(48000,channels)==0&&stream.is_open());
        CHECK(stream.open(48000,channels)==AudioOutput::wrong_state&&f.opens==1);
        CHECK(stream.write(nullptr,1)==AudioOutput::invalid);
        int16_t value=0;CHECK(stream.write(&value,std::numeric_limits<size_t>::max())==AudioOutput::invalid);
        std::vector<int16_t> input(1440*channels);
        for(size_t i=0;i<input.size();++i)input[i]=static_cast<int16_t>((i*37)%30001-15000);
        for(int i=0;i<3;++i)CHECK(stream.write(input.data()+i*480*channels,480)==0);
        CHECK(f.outputs==5&&f.pcm.size()==1280*channels);
        CHECK(stream.drain()==0&&f.outputs==6&&f.pcm.size()==1536*channels);
        for(size_t i=0;i<input.size();++i)CHECK(f.pcm[i]==input[i]);
        for(size_t i=input.size();i<f.pcm.size();++i)CHECK(f.pcm[i]==0);
        CHECK(stream.drain()==0&&f.outputs==6);
        CHECK(stream.close()==0&&!stream.is_open()&&f.closes==1);
        CHECK(stream.close()==0&&f.closes==1);
        CHECK(stream.open(48000,channels)==0&&stream.write(&value,0)==0);
        CHECK(stream.close()==0&&f.closes==2);
    }
    f={};{
        AudioOutput stream(api());f.init_error=-21;
        CHECK(stream.open(48000,1)==-21&&!stream.is_open()&&f.opens==0);
        f.init_error=0;f.open_error=-22;
        CHECK(stream.open(48000,1)==-22&&!stream.is_open()&&f.closes==0);
        f.open_error=0;CHECK(stream.open(48000,1)==0);
        int16_t input[480]={};f.output_error=-23;
        CHECK(stream.write(input,480)==-23&&f.outputs==1);
        CHECK(stream.write(input,480)==-23&&stream.drain()==-23&&f.outputs==1);
        f.close_error=-24;CHECK(stream.close()==-24&&stream.is_open());
        f.close_error=0;CHECK(stream.close()==0&&!stream.is_open());
        f.output_error=0;CHECK(stream.open(48000,1)==0&&stream.write(input,1)==0);
        // Destructor discards the explicitly undrained tail and closes the port.
    }CHECK(f.closes==3&&f.outputs==1);
    return 0;
}
}
