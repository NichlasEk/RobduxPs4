#include "webrtc_audio.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <vector>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
namespace {
struct Fixture {
    int16_t* buffer=nullptr;
    jlong capacity=0,handle=0;
    unsigned channels=0;
    int opens=0,closes=0,open_error=0;
    size_t generated=0;
    std::atomic<int> calls{0},pulls{0};
    int fail_after=3;
    bool throw_on_cache=false,throw_on_pull=false,silent=false;
    std::vector<int16_t> received;
} f;
int init(){return 0;}
int open(unsigned channels){++f.opens;f.channels=channels;return f.open_error?f.open_error:31;}
int output(int h,const int16_t* data){
    if(h!=31)return -88;
    if(f.calls.fetch_add(1)>=f.fail_after)return -77;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    f.received.insert(f.received.end(),data,data+256*f.channels);return 0;
}
int close(int h){if(h!=31)return -88;++f.closes;return 0;}
void cache(JNIEnv* e,jobject,jobject buffer,jlong h){
    f.buffer=static_cast<int16_t*>(e->GetDirectBufferAddress(buffer));f.capacity=e->GetDirectBufferCapacity(buffer);f.handle=h;
    if(f.throw_on_cache)e->ThrowNew(e->FindClass("java/lang/Throwable"),"cache failure");
}
void pull(JNIEnv* e,jobject self,jint bytes,jlong h){
    ++f.pulls;
    if(f.throw_on_pull){e->ThrowNew(e->FindClass("java/lang/Throwable"),"pull failure");return;}
    if(!self||h!=7331||bytes!=f.capacity){e->ThrowNew(e->FindClass("java/lang/Throwable"),"invalid callback");return;}
    for(int i=0;i<bytes/2;++i)f.buffer[i]=f.silent?0:static_cast<int16_t>((f.generated++*17)%30000);
}
}
int test_webrtc_audio(){
    for(unsigned channels:{1u,2u}){
        f.buffer=nullptr;f.capacity=0;f.opens=f.closes=0;f.generated=0;f.calls=0;f.received.clear();
        jnivm::VM vm(false,true);register_webrtc_audio(vm.GetEnv().get(),{init,open,output,close});auto* e=vm.GetJNIEnv();
        auto c=e->FindClass("org/webrtc/voiceengine/WebRtcAudioTrack");CHECK(c);
        auto ctor=e->GetMethodID(c,"<init>","(J)V");CHECK(ctor);auto obj=e->NewObject(c,ctor,(jlong)7331);CHECK(obj);
        auto setup=e->GetMethodID(c,"initPlayout","(IID)I"),start=e->GetMethodID(c,"startPlayout","()Z"),stop=e->GetMethodID(c,"stopPlayout","()Z");CHECK(setup&&start&&stop);
        CHECK(!e->CallBooleanMethod(obj,start));
        CHECK(e->CallIntMethod(obj,setup,48000,(jint)channels,1.0)==-1); // no cache callback
        JNINativeMethod wrong={const_cast<char*>("nativeCacheDirectBufferAddress"),const_cast<char*>("()V"),reinterpret_cast<void*>(cache)};
        CHECK(e->RegisterNatives(c,&wrong,1)==0&&e->CallIntMethod(obj,setup,48000,(jint)channels,1.0)==-1);
        JNINativeMethod methods[]={
            {const_cast<char*>("nativeCacheDirectBufferAddress"),const_cast<char*>("(Ljava/nio/ByteBuffer;J)V"),reinterpret_cast<void*>(cache)},
            {const_cast<char*>("nativeGetPlayoutData"),const_cast<char*>("(IJ)V"),reinterpret_cast<void*>(pull)}};
        CHECK(e->RegisterNatives(c,methods,1)==0);
        CHECK(e->CallIntMethod(obj,setup,44100,(jint)channels,1.0)==-1);
        CHECK(e->CallIntMethod(obj,setup,48000,(jint)channels,2.0)==-1);
        CHECK(e->CallIntMethod(obj,setup,48000,(jint)channels,1.0)==960*(int)channels);
        CHECK(f.buffer&&f.capacity==960*channels&&f.handle==7331);
        CHECK(e->CallIntMethod(obj,setup,48000,(jint)channels,1.0)==-1); // cached address stays fixed
        CHECK(!e->CallBooleanMethod(obj,start)&&f.opens==0); // no pull callback
        CHECK(e->RegisterNatives(c,methods+1,1)==0);
        f.open_error=-66;CHECK(!e->CallBooleanMethod(obj,start)&&f.closes==0);f.open_error=0;
        CHECK(e->CallBooleanMethod(obj,start));
        for(int n=0;n<2000&&f.calls.load()<4;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(f.calls.load()>=4);
        CHECK(!e->CallBooleanMethod(obj,stop)); // asynchronous output failure is not success
        CHECK(f.closes==1&&f.received.size()==768*channels);
        for(size_t i=0;i<f.received.size();++i)CHECK(f.received[i]==static_cast<int16_t>((i*17)%30000));
        CHECK(!e->ExceptionCheck());
        f.pulls=0;f.throw_on_pull=true;CHECK(e->CallBooleanMethod(obj,start));
        // stop joins the worker even when the callback failed first.
        for(int n=0;n<2000&&f.pulls.load()==0;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(f.pulls.load()>0);
        CHECK(!e->CallBooleanMethod(obj,stop)&&f.closes==2);f.throw_on_pull=false;
        f.calls=0;f.fail_after=10000;CHECK(e->CallBooleanMethod(obj,start));
        for(int n=0;n<2000&&f.calls.load()<2;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(f.calls.load()>=2&&e->CallBooleanMethod(obj,stop)&&f.closes==3);
        const int stopped=f.calls.load();CHECK(e->CallBooleanMethod(obj,stop)&&f.calls.load()==stopped);
        f.fail_after=3;
        e->DeleteLocalRef(obj);
        // A cache callback exception leaves its potentially retained address
        // alive, but must never allow playback to start.
        f.throw_on_cache=true;
        auto bad=e->NewObject(c,ctor,(jlong)7331);
        CHECK(e->CallIntMethod(bad,setup,48000,(jint)channels,1.0)==-1&&e->ExceptionCheck());
        e->ExceptionClear();CHECK(!e->CallBooleanMethod(bad,start));
        e->DeleteLocalRef(bad);f.throw_on_cache=false;
        auto mc=e->FindClass("org/webrtc/voiceengine/WebRtcAudioManager");auto mo=e->NewObject(mc,e->GetMethodID(mc,"<init>","(J)V"),(jlong)0);
        CHECK(mo&&!e->CallBooleanMethod(mo,e->GetMethodID(mc,"init","()Z")));
        auto rc=e->FindClass("org/webrtc/voiceengine/WebRtcAudioRecord");auto ro=e->NewObject(rc,e->GetMethodID(rc,"<init>","(J)V"),(jlong)0);
        CHECK(ro&&e->CallIntMethod(ro,e->GetMethodID(rc,"initRecording","(II)I"),48000,1)==-1);
        CHECK(!e->CallBooleanMethod(ro,e->GetMethodID(rc,"startRecording","()Z")));
        CHECK(e->CallBooleanMethod(ro,e->GetMethodID(rc,"stopRecording","()Z")));
        CHECK(!e->ExceptionCheck()&&f.opens==4&&f.closes==3);
    }
#ifdef CORDIAL_ORBIS
    // Same JNI/callback worker with the real output API, not the injected sink.
    // Silence deliberately avoids claiming an audible/physical playback test.
    {
        f.silent=true;f.pulls=0;
        jnivm::VM vm(false,true);register_webrtc_audio(vm.GetEnv().get(),orbis_audio_output_api());auto* e=vm.GetJNIEnv();
        auto c=e->FindClass("org/webrtc/voiceengine/WebRtcAudioTrack");
        JNINativeMethod methods[]={
            {const_cast<char*>("nativeCacheDirectBufferAddress"),const_cast<char*>("(Ljava/nio/ByteBuffer;J)V"),reinterpret_cast<void*>(cache)},
            {const_cast<char*>("nativeGetPlayoutData"),const_cast<char*>("(IJ)V"),reinterpret_cast<void*>(pull)}};
        CHECK(e->RegisterNatives(c,methods,2)==0);
        auto obj=e->NewObject(c,e->GetMethodID(c,"<init>","(J)V"),(jlong)7331);CHECK(obj);
        CHECK(e->CallIntMethod(obj,e->GetMethodID(c,"initPlayout","(IID)I"),48000,1,1.0)==960);
        CHECK(e->CallBooleanMethod(obj,e->GetMethodID(c,"startPlayout","()Z")));
        for(int n=0;n<2000&&f.pulls.load()<4;++n)std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(f.pulls.load()>=4);
        CHECK(e->CallBooleanMethod(obj,e->GetMethodID(c,"stopPlayout","()Z"))&&!e->ExceptionCheck());
        e->DeleteLocalRef(obj);f.silent=false;
    }
#endif
    return 0;
}
}
