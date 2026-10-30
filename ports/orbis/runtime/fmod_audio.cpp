#include "fmod_audio.h"
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <vector>
namespace cordial {
namespace {
class Device : public jnivm::Object {
    AudioOutput output;
    std::mutex lock;
    unsigned channels=0;
public:
    explicit Device(AudioOutputApi api):output(api){}
    jboolean init(jnivm::ENV*,jint ch,jint rate,jint frames,jint count){
        std::lock_guard<std::mutex> guard(lock);
        if(rate!=48000||(ch!=1&&ch!=2)||frames<=0||frames>16384||count<=0||count>64)return JNI_FALSE;
        int r=output.open(rate,ch);
        std::fprintf(stderr,"FMOD AudioDevice init channels=%d rate=%d frames=%d buffers=%d result=%d\n",ch,rate,frames,count,r);
        if(r<0)return JNI_FALSE;
        channels=ch;return JNI_TRUE;
    }
    void write(jnivm::ENV*,std::shared_ptr<jnivm::Array<jbyte>> bytes,jint length){
        std::lock_guard<std::mutex> guard(lock);
        if(!output.is_open())throw std::runtime_error("FMOD output is closed");
        if(!bytes||length<0||length>bytes->getSize()||length>1048576||length%(channels*2))
            throw std::runtime_error("Invalid FMOD PCM buffer");
        if(!length)return;
        // JNI byte arrays need not be aligned. No caller-owned storage survives this call.
        std::vector<int16_t> pcm(length/2);
        std::memcpy(pcm.data(),bytes->getArray(),length);
        if(output.write(pcm.data(),pcm.size()/channels)<0)
            throw std::runtime_error("FMOD native audio output failed");
    }
    void close(jnivm::ENV*){
        std::lock_guard<std::mutex> guard(lock);
        if(output.close()<0)throw std::runtime_error("FMOD native audio close failed");
        channels=0;
    }
};
// Optional Android hardware/media decoder. No compressed-audio backend exists
// here yet: refuse init explicitly; never return fabricated format/PCM data.
class UnavailableDecoder : public jnivm::Object {
public:
    jboolean init(jnivm::ENV*,jlong){
        std::fprintf(stderr,"FMOD MediaCodec decoder unavailable\n");return JNI_FALSE;
    }
    jint read(jnivm::ENV*,std::shared_ptr<jnivm::Array<jbyte>>,jint){throw std::runtime_error("FMOD decoder is not initialized");}
    jint channels(jnivm::ENV*){throw std::runtime_error("FMOD decoder is not initialized");}
    jint rate(jnivm::ENV*){throw std::runtime_error("FMOD decoder is not initialized");}
    jlong length(jnivm::ENV*){throw std::runtime_error("FMOD decoder is not initialized");}
    void seek(jnivm::ENV*,jint){throw std::runtime_error("FMOD decoder is not initialized");}
    void release(jnivm::ENV*){} // No resource can be acquired when init returns false.
};
jboolean unsupported(jnivm::ENV*,jnivm::Class*){return JNI_FALSE;}
}
void register_fmod_audio(jnivm::ENV* env,AudioOutputApi api){
    if(!api.init||!api.open||!api.output||!api.close)throw std::runtime_error("Incomplete FMOD output backend");
    for(const char* name:{"org/fmod/FMOD","org/fmod/AudioDevice","org/fmod/MediaCodec"})
        if(env->GetVM()->classes.count(name))throw std::runtime_error("FMOD audio already registered");
    auto d=env->GetClass<UnavailableDecoder>("org/fmod/MediaCodec");
    d->Hook(env,"<init>",[](jnivm::ENV*,jnivm::Class*){return std::make_shared<UnavailableDecoder>();});
    d->HookInstanceFunction(env,"init",&UnavailableDecoder::init);
    d->HookInstanceFunction(env,"read",&UnavailableDecoder::read);
    d->HookInstanceFunction(env,"getChannelCount",&UnavailableDecoder::channels);
    d->HookInstanceFunction(env,"getSampleRate",&UnavailableDecoder::rate);
    d->HookInstanceFunction(env,"getLength",&UnavailableDecoder::length);
    d->HookInstanceFunction(env,"seek",&UnavailableDecoder::seek);
    d->HookInstanceFunction(env,"release",&UnavailableDecoder::release);
    auto f=env->GetClass("org/fmod/FMOD");
    f->Hook(env,"checkInit",[](jnivm::ENV*,jnivm::Class*) -> jboolean {return JNI_TRUE;});
    f->Hook(env,"supportsLowLatency",&unsupported);
    f->Hook(env,"supportsAAudio",&unsupported);
    auto c=env->GetClass<Device>("org/fmod/AudioDevice");
    c->Hook(env,"<init>",[api](jnivm::ENV*,jnivm::Class*){return std::make_shared<Device>(api);});
    c->HookInstanceFunction(env,"init",&Device::init);
    c->HookInstanceFunction(env,"write",&Device::write);
    c->HookInstanceFunction(env,"close",&Device::close);
}
}
