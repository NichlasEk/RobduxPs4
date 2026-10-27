#include "activity.h"
#include "surface.h"
#include "window.h"
#include <algorithm>
#include <stdexcept>
using namespace jnivm;
namespace {
constexpr const char* name="com/google/androidgamesdk/GameActivity";
class Insets:public Object {
public:jint left=0,top=0,right=0,bottom=0;
};
class Activity:public Object {
public:
    std::function<bool()> bootstrap;
    std::shared_ptr<std::atomic<bool>> finish_request;
    void finish(){if(finish_request)*finish_request=true;}
    void setWindowFlags(ENV* env,jint flags,jint mask){
        // This surface has no Android status bar. It cannot request host power
        // policy, secure capture, or restore Android window decorations.
        constexpr jint fullscreen=0x400;
        if((mask&~fullscreen)||(mask&fullscreen&&!(flags&fullscreen)))
            env->GetJNIEnv()->ThrowNew(env->GetJNIEnv()->FindClass("java/lang/Throwable"),"unsupported Orbis window flags");
    }
    std::shared_ptr<Insets> getWindowInsets(ENV*,jint){return std::make_shared<Insets>();}
    std::shared_ptr<Insets> getWaterfallInsets(ENV*){return std::make_shared<Insets>();}
    void bootstrapTheApp(ENV* env){
        if(!bootstrap||!bootstrap())env->GetJNIEnv()->ThrowNew(env->GetJNIEnv()->FindClass("java/lang/Throwable"),"Orbis application bootstrap is unavailable");
    }
};
// Asset access uses the installed archive via AAssetManager_fromJava.
class Assets:public Object {};
class Configuration:public Object {
public:
    jfloat fontScale=1.0f;
    // Explicit diagnostic display policy: one dp per pixel, no touch/keyboard,
    // no SIM, no claimed Android version or user appearance preference.
    jint densityDpi=160,screenWidthDp=0,screenHeightDp=0,smallestScreenWidthDp=0;
    jint orientation=0,screenLayout=0,uiMode=0,colorMode=0,touchscreen=1;
    jint keyboard=1,keyboardHidden=0,hardKeyboardHidden=0,navigation=1,navigationHidden=0;
    jint mcc=0,mnc=0,fontWeightAdjustment=0;
};
void* native(ENV* env,const char* method,const char* signature){
    auto c=env->GetVM()->classes.at(name);std::lock_guard<std::mutex> lock(c->mtx);
    auto n=c->natives.find(method);if(n==c->natives.end())return nullptr;
    for(const auto& m:c->methods)if(m->name==method&&m->signature==signature&&m->native==n->second)return n->second;
    return nullptr;
}
}
namespace cordial {
ActivityBoundary::ActivityBoundary(ENV* env,void* window,std::function<bool()> bootstrap):env_(env){
    width_=cordial_window_width(window);height_=cordial_window_height(window);
    if(width_<=0||height_<=0)throw std::runtime_error("Activity requires a live native window");
    if(env->GetVM()->classes.count(name))throw std::runtime_error("Activity already registered");
    auto c=env->GetClass<Activity>(name);c->Hook(env,"bootstrapTheApp",&Activity::bootstrapTheApp);
    c->Hook(env,"finish",&Activity::finish);
    auto insets=env->GetClass<Insets>("androidx/core/graphics/Insets");
    insets->HookInstance(env,"left",&Insets::left);insets->HookInstance(env,"top",&Insets::top);
    insets->HookInstance(env,"right",&Insets::right);insets->HookInstance(env,"bottom",&Insets::bottom);
    c->Hook(env,"setWindowFlags",&Activity::setWindowFlags);
    c->Hook(env,"getWindowInsets",&Activity::getWindowInsets);
    c->Hook(env,"getWaterfallInsets",&Activity::getWaterfallInsets);
    env->GetClass<Assets>("android/content/res/AssetManager");
    auto config=env->GetClass<Configuration>("android/content/res/Configuration");
#define FIELD(f) config->HookInstance(env,#f,&Configuration::f)
    FIELD(fontScale);FIELD(densityDpi);FIELD(screenWidthDp);FIELD(screenHeightDp);FIELD(smallestScreenWidthDp);FIELD(orientation);
    FIELD(screenLayout);FIELD(uiMode);FIELD(colorMode);FIELD(touchscreen);FIELD(keyboard);FIELD(keyboardHidden);FIELD(hardKeyboardHidden);
    FIELD(navigation);FIELD(navigationHidden);FIELD(mcc);FIELD(mnc);FIELD(fontWeightAdjustment);
#undef FIELD
    auto a=std::make_shared<Activity>();a->bootstrap=std::move(bootstrap);a->finish_request=finish_;
    auto cfg=std::make_shared<Configuration>();cfg->screenWidthDp=width_;cfg->screenHeightDp=height_;
    cfg->smallestScreenWidthDp=std::min(width_,height_);cfg->orientation=width_>=height_?2:1;
    auto* e=env->GetJNIEnv();
    auto retain=[e](jobject local){auto global=e->NewGlobalRef(local);e->DeleteLocalRef(local);return global;};
    activity_=retain(JNITypes<std::shared_ptr<Activity>>::ToJNIType(env,a));
    assets_=retain(JNITypes<std::shared_ptr<Assets>>::ToJNIType(env,std::make_shared<Assets>()));
    config_=retain(JNITypes<std::shared_ptr<Configuration>>::ToJNIType(env,cfg));
    surface_=retain(create_surface(e,window));
    if(!activity_||!assets_||!config_||!surface_){state_=State::failed;error_="Activity JNI allocation failed";}
}
ActivityBoundary::~ActivityBoundary(){
    auto* e=env_->GetJNIEnv();for(auto ref:{surface_,config_,assets_,activity_})if(ref)e->DeleteGlobalRef(ref);
}
bool ActivityBoundary::initialize(void* fn,const char* internal,const char* obb,const char* external){
    if(state_!=State::fresh||!fn||!internal||!obb||!external){error_="invalid Activity init state/arguments";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before Activity init";return false;}
    state_=State::failed;
    auto a=e->NewStringUTF(internal),b=e->NewStringUTF(obb),c=e->NewStringUTF(external);
    using Init=jlong(*)(JNIEnv*,jobject,jstring,jstring,jstring,jobject,jbyteArray,jobject);
    try{handle_=reinterpret_cast<Init>(fn)(e,activity_,a,b,c,assets_,nullptr,config_);}
    catch(...){e->DeleteLocalRef(a);e->DeleteLocalRef(b);e->DeleteLocalRef(c);error_="Activity initializer threw";return false;}
    e->DeleteLocalRef(a);e->DeleteLocalRef(b);e->DeleteLocalRef(c);
    if(e->ExceptionCheck()||!handle_||finish_requested()){error_="Activity initializer returned no handle, a pending exception, or requested finish";return false;}
    state_=State::initialized;return true;
}
bool ActivityBoundary::start(){
    if(state_!=State::initialized||finish_requested()){error_="Activity not initialized or already advanced";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before lifecycle";return false;}
    const char* methods[]={"onStartNative","onResumeNative","onSurfaceCreatedNative","onSurfaceChangedNative","onContentRectChangedNative","onWindowFocusChangedNative"};
    const char* signatures[]={"(J)V","(J)V","(JLandroid/view/Surface;)V","(JLandroid/view/Surface;III)V","(JIIII)V","(JZ)V"};
    void* callbacks[6];
    for(int i=0;i<6;++i){callbacks[i]=native(env_,methods[i],signatures[i]);if(!callbacks[i]){error_=methods[i];return false;}}
    // Preflight every callback before any lifecycle side effect. A callback
    // exception makes the partial transition terminal; never replay it.
    state_=State::failed;
    try{
        for(int i=0;i<6;++i){
            switch(i){
            case 0:case 1:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong)>(callbacks[i])(e,activity_,handle_);break;
            case 2:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jobject)>(callbacks[i])(e,activity_,handle_,surface_);break;
            case 3:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jobject,jint,jint,jint)>(callbacks[i])(e,activity_,handle_,surface_,1,width_,height_);break;
            case 4:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jint,jint,jint,jint)>(callbacks[i])(e,activity_,handle_,0,0,width_,height_);break;
            case 5:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jboolean)>(callbacks[i])(e,activity_,handle_,JNI_TRUE);break;
            }
            if(e->ExceptionCheck()||finish_requested()){error_=methods[i];return false;}
        }
    }catch(...){error_="lifecycle callback threw";return false;}
    state_=State::started;return true;
}
}
