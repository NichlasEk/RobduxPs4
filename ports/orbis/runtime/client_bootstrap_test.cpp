#include "client_bootstrap.h"
#include <atomic>
#include <cstring>
#include <chrono>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
namespace {
std::atomic<int> settings_calls{0},flags_calls{0};int mode=0;
jint settings(JNIEnv* e,jclass,jstring a,jstring b,jstring c){
    ++settings_calls;std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto text=e->GetStringUTFChars(a,nullptr);bool valid=text&&!std::strcmp(text,"{\"applicationSettings\":{}}");e->ReleaseStringUTFChars(a,text);
    if(!valid||e->GetStringLength(b)||e->GetStringLength(c))return 7;
    if(mode==1)return 1;
    if(mode==2){e->ThrowNew(e->FindClass("java/lang/Throwable"),"settings exception");return 0;}
    return 0;
}
jobject flags(JNIEnv* e,jclass,jobjectArray names){
    ++flags_calls;if(mode==3)return nullptr;
    if(e->GetArrayLength(names)!=2)return nullptr;
    auto c=e->FindClass("com/roblox/client/flags/NativeFlagsInitResult");auto ctor=e->GetMethodID(c,"<init>","(I)V");if(!ctor)return nullptr;
    auto result=e->NewObject(c,ctor,17);auto add=e->GetMethodID(c,"addBoolean","(Ljava/lang/String;ZZ)V");if(!add)return nullptr;
    for(int i=0;i<2;++i){auto name=(jstring)e->GetObjectArrayElement(names,i);auto text=e->GetStringUTFChars(name,nullptr);
        bool valid=text&&!std::strcmp(text,i?"FlagB":"FlagA");e->ReleaseStringUTFChars(name,text);if(!valid)return nullptr;
        e->CallVoidMethod(result,add,name,(jboolean)(i==0),JNI_FALSE);
    }
    auto resolve=e->GetMethodID(c,"resolveFlagValue","(Ljava/lang/String;)Z");
    if(!e->CallBooleanMethod(result,resolve,e->NewStringUTF("FlagA"))||e->CallBooleanMethod(result,resolve,e->NewStringUTF("FlagB")))return nullptr;
    auto map=e->CallObjectMethod(result,e->GetMethodID(c,"getBooleanCachedMap","()Ljava/util/Map;"));auto mc=e->GetObjectClass(map);
    if(e->CallIntMethod(map,e->GetMethodID(mc,"size","()I"))!=2||e->CallBooleanMethod(map,e->GetMethodID(mc,"isEmpty","()Z")))return nullptr;
    return result;
}
}
int test_client_bootstrap(){
    for(mode=0;mode<4;++mode){
        settings_calls=0;flags_calls=0;jnivm::VM vm(false,true);
        ClientBootstrap bootstrap(&vm,reinterpret_cast<void*>(settings),reinterpret_cast<void*>(flags),"{\"applicationSettings\":{}}","FlagA\r\n\nFlagB \n");
        if(mode==0){
            bool a=false,b=false;
            std::thread first([&]{a=bootstrap.run();std::lock_guard<std::mutex> lock(vm.mtx);a=a&&!vm.GetEnv();});
            std::thread second([&]{b=bootstrap.run();std::lock_guard<std::mutex> lock(vm.mtx);b=b&&!vm.GetEnv();});
            first.join();second.join();CHECK(a&&b&&bootstrap.run());
            auto status=bootstrap.status();CHECK(status.complete&&status.provider_id==17&&status.cached_flags==2&&status.settings_code==0);
            CHECK(settings_calls==1&&flags_calls==1);
        }else{
            CHECK(!bootstrap.run()&&!bootstrap.run()&&!bootstrap.status().complete&&settings_calls==1);
            CHECK(flags_calls==(mode==3?1:0));
            CHECK(vm.GetJNIEnv()->ExceptionCheck()==(mode==2));vm.GetJNIEnv()->ExceptionClear();
        }
    }
    return 0;
}
}
