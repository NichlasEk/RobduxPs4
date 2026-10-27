#include "webrtc_audio.h"
#include <atomic>
#include <thread>
#include <vector>
#include <cmath>
#include <stdexcept>
using namespace jnivm;
namespace {
constexpr const char* track_name="org/webrtc/voiceengine/WebRtcAudioTrack";
// RegisterNatives in libjnivm indexes names alone. Check the descriptor too
// before crossing into client code; a same-name, wrong-signature pointer is unsafe.
void* native(ENV* env,const char* name,const char* signature){
    auto c=env->GetVM()->classes.at(track_name);
    std::lock_guard<std::mutex> lock(c->mtx);
    auto n=c->natives.find(name);if(n==c->natives.end())return nullptr;
    for(const auto& m:c->methods)
        if(m->name==name&&m->signature==signature&&m->native==n->second)return n->second;
    return nullptr;
}
struct Playback {
    explicit Playback(cordial::AudioOutputApi api):output(api){}
    cordial::AudioOutput output;
    std::mutex control;
    std::thread worker;
    std::atomic<bool> running{false};
    std::atomic<int> error{0};
    std::vector<int16_t> pcm;
    unsigned channels=0;
    bool ready=false;
    VM* vm=nullptr;
    jlong handle=0;
};
thread_local Playback* current_pump=nullptr;
class Track : public Object {
public:
    std::shared_ptr<Playback> p;
    explicit Track(cordial::AudioOutputApi api):p(std::make_shared<Playback>(api)){}
    ~Track(){stop_impl(true);}
    bool stop_impl(bool destroying=false){
        // A callback may release its last Java reference on the audio thread.
        // The worker owns Playback separately and performs backend cleanup.
        if(current_pump==p.get()){
            p->running=false;
            if(destroying&&p->worker.joinable())p->worker.detach();
            return false;
        }
        std::lock_guard<std::mutex> lock(p->control);
        p->running=false;
        if(p->worker.joinable())p->worker.join();
        const int r=p->output.close();
        return r>=0&&p->error.load()>=0;
    }
    static jint init(ENV* env,Object* obj,jint rate,jint channels,jdouble factor){
        auto* t=dynamic_cast<Track*>(obj);if(!t)return -1;auto p=t->p;
        if(current_pump==p.get())return -1;
        std::lock_guard<std::mutex> lock(p->control);
        if(p->worker.joinable()||p->output.is_open()||rate!=48000||(channels!=1&&channels!=2)||!std::isfinite(factor)||factor!=1.0)return -1;
        auto fn=native(env,"nativeCacheDirectBufferAddress","(Ljava/nio/ByteBuffer;J)V");if(!fn)return -1;
        // Do not replace an address retained by native code on repeat init.
        if(!p->pcm.empty())return -1;
        p->pcm.resize(480*channels);p->channels=channels;p->vm=env->GetVM();
        auto* e=env->GetJNIEnv();auto buf=e->NewDirectByteBuffer(p->pcm.data(),p->pcm.size()*2);
        if(!buf){p->pcm.clear();return -1;}
        auto self=JNITypes<std::shared_ptr<Track>>::ToJNIType(env,std::static_pointer_cast<Track>(t->shared_from_this()));
        reinterpret_cast<void(*)(JNIEnv*,jobject,jobject,jlong)>(fn)(e,self,buf,p->handle);
        e->DeleteLocalRef(buf);e->DeleteLocalRef(self);
        // Keep the address alive even if the callback reports an exception.
        if(e->ExceptionCheck())return -1;
        p->ready=true;return static_cast<jint>(p->pcm.size()*2);
    }
    static jboolean start(ENV* env,Object* obj){
        auto* t=dynamic_cast<Track*>(obj);if(!t)return false;auto p=t->p;
        if(current_pump==p.get())return false;
        std::lock_guard<std::mutex> lock(p->control);
        if(p->running)return true;
        if(p->worker.joinable()||!p->ready)return false;
        auto fn=native(env,"nativeGetPlayoutData","(IJ)V");if(!fn)return false;
        int r=p->output.open(48000,p->channels);if(r<0){p->error=r;return false;}
        p->error=0;p->running=true;
        std::weak_ptr<Track> weak=std::static_pointer_cast<Track>(t->shared_from_this());
        try {p->worker=std::thread([p,weak,fn]{
            current_pump=p.get();JNIEnv* e=nullptr;
            auto* vm=p->vm->GetJavaVM();
            if(vm->AttachCurrentThread(&e,nullptr)!=JNI_OK||!e){p->error=-1;p->running=false;}
            try {
                while(p->running){
                    auto self=weak.lock();if(!self)break;
                    e->PushLocalFrame(8);
                    auto thiz=JNITypes<std::shared_ptr<Track>>::ToJNIType(p->vm->GetEnv().get(),self);
                    reinterpret_cast<void(*)(JNIEnv*,jobject,jint,jlong)>(fn)(e,thiz,static_cast<jint>(p->pcm.size()*2),p->handle);
                    const bool exception=e->ExceptionCheck();e->PopLocalFrame(nullptr);
                    if(exception){p->error=-1;break;}
                    if(!p->running)break;
                    const int r=p->output.write(p->pcm.data(),480);
                    if(r<0){p->error=r;break;}
                }
            }catch(...){p->error=-1;}
            p->running=false;
            const int r=p->output.close();if(r<0)p->error=r;
            if(e)vm->DetachCurrentThread();current_pump=nullptr;
        });}catch(...){p->running=false;p->output.close();return false;}
        return true;
    }
    static jboolean stop(ENV*,Object* obj){auto* t=dynamic_cast<Track*>(obj);return t&&t->stop_impl();}
    static void release(ENV*,Object* obj){auto* t=dynamic_cast<Track*>(obj);if(t)t->stop_impl();}
    static jint frames(ENV*,Object* obj){auto* t=dynamic_cast<Track*>(obj);return t&&!t->p->pcm.empty()?480:0;}
};
// Explicit unavailable-device contracts. No capture port, fake samples, or
// successful full-duplex init; these are not placeholder successful classes.
class Record : public Object {
public:
    static std::shared_ptr<Record> ctor(ENV*,Class*,jlong){return std::make_shared<Record>();}
    static jint init(ENV*,Object*,jint,jint){return -1;}
    static jboolean start(ENV*,Object*){return false;}
    static jboolean stop(ENV*,Object*){return true;} // no resources were acquired
    static void release(ENV*,Object*){}
    static jboolean effect(ENV*,Object*,jboolean){return false;}
};
class Manager : public Object {
public:
    static std::shared_ptr<Manager> ctor(ENV*,Class*,jlong){return std::make_shared<Manager>();}
    static jboolean init(ENV*,Object*){return false;} // capture is unavailable
    static void dispose(ENV*,Object*){}
};
}
namespace cordial {
void register_webrtc_audio(ENV* env,AudioOutputApi api){
    for(const char* name:{track_name,"org/webrtc/voiceengine/WebRtcAudioRecord","org/webrtc/voiceengine/WebRtcAudioManager"})
        if(env->GetVM()->classes.count(name))throw std::runtime_error("WebRTC audio already registered");
    auto c=env->GetClass<Track>(track_name);
    auto ctor=[api](ENV*,Class*,jlong h){auto t=std::make_shared<Track>(api);t->p->handle=h;return t;};
    c->Hook(env,"<init>",std::move(ctor));
    c->HookInstanceFunction(env,"initPlayout",&Track::init);
    c->HookInstanceFunction(env,"startPlayout",&Track::start);
    c->HookInstanceFunction(env,"stopPlayout",&Track::stop);
    c->HookInstanceFunction(env,"releaseAudioResources",&Track::release);
    c->HookInstanceFunction(env,"getBufferSizeInFrames",&Track::frames);
    c=env->GetClass<Record>("org/webrtc/voiceengine/WebRtcAudioRecord");
    c->Hook(env,"<init>",&Record::ctor);c->HookInstanceFunction(env,"initRecording",&Record::init);
    c->HookInstanceFunction(env,"startRecording",&Record::start);c->HookInstanceFunction(env,"stopRecording",&Record::stop);
    c->HookInstanceFunction(env,"releaseAudioResources",&Record::release);
    c->HookInstanceFunction(env,"enableBuiltInAEC",&Record::effect);c->HookInstanceFunction(env,"enableBuiltInNS",&Record::effect);
    c=env->GetClass<Manager>("org/webrtc/voiceengine/WebRtcAudioManager");
    c->Hook(env,"<init>",&Manager::ctor);c->HookInstanceFunction(env,"init",&Manager::init);c->HookInstanceFunction(env,"dispose",&Manager::dispose);
}
}
