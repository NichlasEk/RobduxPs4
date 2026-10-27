#include "activity.h"
#include "surface.h"
#include "window.h"
#include <cstring>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
namespace {
int stage=0,fail_stage=-1;bool valid=true;void* window=nullptr;jobject activity=nullptr;
void step(JNIEnv* e,jobject self,jlong handle,int expected){
    valid=valid&&stage==expected&&handle==1234&&e->IsSameObject(self,activity);++stage;
    if(expected==fail_stage)e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected lifecycle error");
}
void start(JNIEnv* e,jobject s,jlong h){step(e,s,h,0);}
void resume(JNIEnv* e,jobject s,jlong h){step(e,s,h,1);}
void surface(JNIEnv* e,jobject s,jlong h,jobject value){
    step(e,s,h,2);auto fn=reinterpret_cast<void*(*)(JNIEnv*,jobject)>(window_symbols().at("ANativeWindow_fromSurface"));
    auto p=fn(e,value);valid=valid&&p==window;if(p)cordial_window_release(p);
}
void changed(JNIEnv* e,jobject s,jlong h,jobject value,jint format,jint w,jint height){
    step(e,s,h,3);valid=valid&&value&&format==1&&w==640&&height==360;
}
void rect(JNIEnv* e,jobject s,jlong h,jint x,jint y,jint w,jint height){step(e,s,h,4);valid=valid&&!x&&!y&&w==640&&height==360;}
void focus(JNIEnv* e,jobject s,jlong h,jboolean focused){step(e,s,h,5);valid=valid&&focused;}
jlong init(JNIEnv* e,jobject self,jstring a,jstring b,jstring c,jobject assets,jbyteArray saved,jobject cfg){
    activity=self;valid=valid&&assets&&cfg&&!saved;
    for(auto pair:{std::make_pair(a,"/internal"),std::make_pair(b,"/obb"),std::make_pair(c,"/external")}){
        auto bytes=e->GetStringUTFChars(pair.first,nullptr);valid=valid&&bytes&&!std::strcmp(bytes,pair.second);e->ReleaseStringUTFChars(pair.first,bytes);
    }
    auto cc=e->GetObjectClass(cfg);valid=valid&&e->GetIntField(cfg,e->GetFieldID(cc,"screenWidthDp","I"))==640;
    auto ac=e->GetObjectClass(self);e->CallVoidMethod(self,e->GetMethodID(ac,"bootstrapTheApp","()V"));
    return 1234;
}
JNINativeMethod methods[]={
 {const_cast<char*>("onStartNative"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(start)},
 {const_cast<char*>("onResumeNative"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(resume)},
 {const_cast<char*>("onSurfaceCreatedNative"),const_cast<char*>("(JLandroid/view/Surface;)V"),reinterpret_cast<void*>(surface)},
 {const_cast<char*>("onSurfaceChangedNative"),const_cast<char*>("(JLandroid/view/Surface;III)V"),reinterpret_cast<void*>(changed)},
 {const_cast<char*>("onContentRectChangedNative"),const_cast<char*>("(JIIII)V"),reinterpret_cast<void*>(rect)},
 {const_cast<char*>("onWindowFocusChangedNative"),const_cast<char*>("(JZ)V"),reinterpret_cast<void*>(focus)}};
}
int test_activity_boundary(){
    for(int mode=0;mode<4;++mode){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);CHECK(window);
        stage=0;valid=true;fail_stage=mode==2?1:-1;int bootstraps=0;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[&]{++bootstraps;return mode!=1;});
            CHECK(cordial_window_references(window)==2&&!context.start());
            CHECK(!context.initialize(nullptr,"/internal","/obb","/external")&&bootstraps==0);
            const bool initialized=context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external");
            CHECK(bootstraps==1&&valid);
            if(mode==1){CHECK(!initialized&&e->ExceptionCheck()&&!context.start()&&stage==0);e->ExceptionClear();}
            else {
                CHECK(initialized&&context.handle()==1234&&!e->ExceptionCheck());
                CHECK(!context.start()&&stage==0);
                auto cls=e->FindClass("com/google/androidgamesdk/GameActivity");
                auto flags=e->GetMethodID(cls,"setWindowFlags","(II)V");CHECK(flags);
                e->CallVoidMethod(activity,flags,0x400,0x400);CHECK(!e->ExceptionCheck());
                e->CallVoidMethod(activity,flags,0x80,0x80);CHECK(e->ExceptionCheck());e->ExceptionClear();
                e->CallVoidMethod(activity,flags,0,0x400);CHECK(e->ExceptionCheck());e->ExceptionClear();
                CHECK(!e->GetMethodID(cls,"getWindowInsets","(I)Ljava/lang/Object;"));
                auto wi=e->GetMethodID(cls,"getWindowInsets","(I)Landroidx/core/graphics/Insets;");CHECK(wi);
                auto insets=e->CallObjectMethod(activity,wi,0);CHECK(insets);
                CHECK(e->IsSameObject(e->GetObjectClass(insets),e->FindClass("androidx/core/graphics/Insets")));
                CHECK(e->GetMethodID(cls,"getWaterfallInsets","()Landroidx/core/graphics/Insets;"));
                auto ic=e->GetObjectClass(insets);
                for(const char* edge:{"left","top","right","bottom"})CHECK(e->GetIntField(insets,e->GetFieldID(ic,edge,"I"))==0);
                e->DeleteLocalRef(insets);
                CHECK(e->RegisterNatives(cls,methods,5)==0&&!context.start()&&stage==0);
                auto wrong=methods[5];wrong.signature=const_cast<char*>("(J)V");
                CHECK(e->RegisterNatives(cls,&wrong,1)==0&&!context.start()&&stage==0);
                CHECK(e->RegisterNatives(cls,methods+5,1)==0);
                if(mode==3){
                    e->CallVoidMethod(activity,e->GetMethodID(cls,"finish","()V"));
                    CHECK(context.finish_requested()&&!context.start()&&stage==0);
                }
                else if(mode==2){CHECK(!context.start()&&stage==2&&e->ExceptionCheck());e->ExceptionClear();CHECK(!context.start()&&stage==2);}
                else {CHECK(context.start()&&stage==6&&valid);CHECK(!context.start()&&stage==6);}
            }
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);CHECK(!cordial_window_references(window));
    }
    return 0;
}
}
