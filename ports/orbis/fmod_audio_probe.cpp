#include "runtime/fmod_audio.h"
#include <cstdio>
#include <vector>
#define CHECK(x) do{if(!(x)){std::fprintf(out,"FAIL FMOD line=%d\n",__LINE__);return 1;}}while(0)
namespace {
unsigned channels;int open_error=0,write_error=0,close_error=0,closes=0;
std::vector<int16_t> received;
int init(){return 0;}
int open(unsigned c){channels=c;return open_error?open_error:23;}
int output(int h,const int16_t* p){if(h!=23)return -99;if(write_error)return write_error;received.insert(received.end(),p,p+256*channels);return 0;}
int close(int h){if(h!=23)return -99;++closes;return close_error;}
}
int main(){
    FILE* out=stdout;
#ifdef CORDIAL_ORBIS
    out=std::fopen("/data/cordial-fmod-audio-probe.log","w");if(!out)return 2;
#endif
    std::setvbuf(out,nullptr,_IONBF,0);
    for(int ch:{1,2}){
        jnivm::VM vm(false,true);cordial::register_fmod_audio(vm.GetEnv().get(),{init,open,output,close});auto e=vm.GetJNIEnv();
        auto decoder=e->FindClass("org/fmod/MediaCodec");CHECK(decoder);
        auto dec=e->NewObject(decoder,e->GetMethodID(decoder,"<init>","()V"));CHECK(dec);
        CHECK(!e->CallBooleanMethod(dec,e->GetMethodID(decoder,"init","(J)Z"),(jlong)1));
        CHECK(!e->ExceptionCheck());
        e->CallIntMethod(dec,e->GetMethodID(decoder,"getSampleRate","()I"));CHECK(e->ExceptionCheck());e->ExceptionClear();
        e->CallVoidMethod(dec,e->GetMethodID(decoder,"release","()V"));CHECK(!e->ExceptionCheck());
        auto f=e->FindClass("org/fmod/FMOD");CHECK(f);
        CHECK(e->CallStaticBooleanMethod(f,e->GetStaticMethodID(f,"checkInit","()Z")));
        CHECK(!e->CallStaticBooleanMethod(f,e->GetStaticMethodID(f,"supportsAAudio","()Z")));
        CHECK(!e->CallStaticBooleanMethod(f,e->GetStaticMethodID(f,"supportsLowLatency","()Z")));
        auto c=e->FindClass("org/fmod/AudioDevice");CHECK(c);
        auto obj=e->NewObject(c,e->GetMethodID(c,"<init>","()V"));CHECK(obj);
        auto setup=e->GetMethodID(c,"init","(IIII)Z"),write=e->GetMethodID(c,"write","([BI)V"),stop=e->GetMethodID(c,"close","()V");CHECK(setup&&write&&stop);
        CHECK(!e->CallBooleanMethod(obj,setup,ch,44100,512,4));
        CHECK(!e->CallBooleanMethod(obj,setup,ch,48000,0,4));
        open_error=-7;CHECK(!e->CallBooleanMethod(obj,setup,ch,48000,512,4));open_error=0;
        CHECK(e->CallBooleanMethod(obj,setup,ch,48000,512,4));
        CHECK(!e->CallBooleanMethod(obj,setup,ch,48000,512,4));
        std::vector<int16_t> pcm(512*ch);for(size_t i=0;i<pcm.size();++i)pcm[i]=static_cast<int16_t>(i*19);
        auto bytes=e->NewByteArray(pcm.size()*2);e->SetByteArrayRegion(bytes,0,pcm.size()*2,reinterpret_cast<const jbyte*>(pcm.data()));
        received.clear();e->CallVoidMethod(obj,write,bytes,512*ch*2);CHECK(!e->ExceptionCheck()&&received==pcm);
        // Dispatch must not accumulate private class references on an attached
        // audio thread that repeatedly reuses the same JNI byte array.
        const auto refs=vm.GetEnv()->localframe.front().size();
        for(int n=0;n<4096;++n){
            received.clear();e->CallVoidMethod(obj,write,bytes,512*ch*2);
            CHECK(!e->ExceptionCheck()&&received==pcm);
        }
        std::fprintf(out,"FMOD repeated dispatch references before=%zu after=%zu\n",refs,vm.GetEnv()->localframe.front().size());
        CHECK(vm.GetEnv()->localframe.front().size()==refs);
        e->CallVoidMethod(obj,write,bytes,1);CHECK(e->ExceptionCheck());e->ExceptionClear();
        e->CallVoidMethod(obj,write,bytes,-1);CHECK(e->ExceptionCheck());e->ExceptionClear();
        e->CallVoidMethod(obj,write,bytes,512*ch*2+2);CHECK(e->ExceptionCheck());e->ExceptionClear();
        write_error=-8;e->CallVoidMethod(obj,write,bytes,512*ch*2);CHECK(e->ExceptionCheck());e->ExceptionClear();write_error=0;
        e->CallVoidMethod(obj,write,bytes,512*ch*2);CHECK(e->ExceptionCheck());e->ExceptionClear();
        close_error=-9;e->CallVoidMethod(obj,stop);CHECK(e->ExceptionCheck());e->ExceptionClear();close_error=0;
        CHECK(!e->CallBooleanMethod(obj,setup,ch,48000,512,4));
        e->CallVoidMethod(obj,stop);CHECK(!e->ExceptionCheck());
        e->CallVoidMethod(obj,write,bytes,512*ch*2);CHECK(e->ExceptionCheck());e->ExceptionClear();
        CHECK(e->CallBooleanMethod(obj,setup,ch,48000,512,4));e->CallVoidMethod(obj,stop);CHECK(!e->ExceptionCheck());
    }
#ifdef CORDIAL_ORBIS
    // Exercise the same JNI path with a real device, using only silence.
    jnivm::VM vm(false,true);cordial::register_fmod_audio(vm.GetEnv().get(),cordial::orbis_audio_output_api());auto e=vm.GetJNIEnv();
    auto c=e->FindClass("org/fmod/AudioDevice");auto obj=e->NewObject(c,e->GetMethodID(c,"<init>","()V"));
    CHECK(e->CallBooleanMethod(obj,e->GetMethodID(c,"init","(IIII)Z"),2,48000,512,4));
    auto bytes=e->NewByteArray(2048);std::vector<jbyte> silence(2048,0);e->SetByteArrayRegion(bytes,0,2048,silence.data());
    e->CallVoidMethod(obj,e->GetMethodID(c,"write","([BI)V"),bytes,2048);CHECK(!e->ExceptionCheck());
    e->CallVoidMethod(obj,e->GetMethodID(c,"close","()V"));CHECK(!e->ExceptionCheck());
#endif
    std::fprintf(out,"PASS FMOD JNI PCM/errors/close/reopen\n");
    if(out!=stdout)std::fclose(out);return 0;
}
