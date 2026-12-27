#include "cordial_identity_diagnostic.h"
#include "app_params.h"
#include "pad_pointer.h"
#include "native_gamepad.h"
#include "activity.h"
#include "game_input_seed.h"
#include "surface.h"
#include "window.h"
#include <cstring>
#include <sys/stat.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
namespace {
bool valid=true;
int gamepad_calls=0;bool gamepad_throw=false;
void gamepad_call(JNIEnv* e,jclass cls,jint id,bool args){
    valid=valid&&args&&id==0&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeInputInterface"));
    ++gamepad_calls;
    if(gamepad_throw)e->ThrowNew(e->FindClass("java/lang/Throwable"),"gamepad failure");
}
void gamepad_connect(JNIEnv* e,jclass cls,jint id,jint type){gamepad_call(e,cls,id,type==1);}
void gamepad_disconnect(JNIEnv* e,jclass cls,jint id){gamepad_call(e,cls,id,true);}
void gamepad_key(JNIEnv* e,jclass cls,jint id,jint key,jboolean supported,jint type){
    gamepad_call(e,cls,id,key==96&&supported==JNI_TRUE&&type==1);
}
void gamepad_motion(JNIEnv* e,jclass cls,jint id,jint axis,jint source,jboolean supported,jint type){
    gamepad_call(e,cls,id,axis==11&&source==0x01000411&&supported==JNI_TRUE&&type==1);
}
void gamepad_button(JNIEnv* e,jclass cls,jint id,jint key,jint value){
    gamepad_call(e,cls,id,key==96&&value==(gamepad_calls==3?1:0));
}
void gamepad_axis(JNIEnv* e,jclass cls,jint id,jint axis,jfloat x,jfloat y,jfloat z){
    gamepad_call(e,cls,id,axis==11&&x==-.25f&&y==.5f&&z==0);
}
int pointer_calls=0;bool pointer_throw=false;
int wheel_calls=0;bool wheel_throw=false;
void pointer_wheel(JNIEnv* e,jclass cls,jfloat x,jfloat y,jfloat steps){
    valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeInputInterface"))
          &&x==20&&y==30&&steps==-1;
    ++wheel_calls;
    if(wheel_throw)e->ThrowNew(e->FindClass("java/lang/Throwable"),"wheel failure");
}
void pointer_move(JNIEnv* e,jclass cls,jfloat x,jfloat y,jfloat dx,jfloat dy){
    valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeInputInterface"))&&x==20&&y==30&&dx==2&&dy==3;++pointer_calls;
    if(pointer_throw)e->ThrowNew(e->FindClass("java/lang/Throwable"),"input failure");
}
void pointer_click(JNIEnv* e,jclass cls,jfloat x,jfloat y,jboolean down,jint button){valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeInputInterface"))&&x==20&&y==30&&down==JNI_TRUE&&button==0;++pointer_calls;}
void pointer_back(JNIEnv* e,jclass cls,jboolean down,jint key,jint mods,jboolean repeat){valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"))&&down==JNI_FALSE&&key==1&&!mods&&!repeat;++pointer_calls;}
int key_calls=0;bool key_throw=false;
void movement_key(JNIEnv* e,jclass cls,jboolean down,jint key,jint mods,jboolean repeat){
    valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"))&&key==17&&!mods&&!repeat&&down==(key_calls?JNI_FALSE:JNI_TRUE);++key_calls;
    if(key_throw)e->ThrowNew(e->FindClass("java/lang/Throwable"),"key failure");
}
int text_calls=0;
void sync_text(JNIEnv* e,jclass cls,jstring text,jint cursor){
    auto chars=e->GetStringChars(text,nullptr);
    valid=valid&&text_calls==0&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"))&&cursor==4&&e->GetStringLength(text)==4&&chars[0]=='A'&&chars[1]==0xe5&&chars[2]==0xd83d&&chars[3]==0xde80;
    e->ReleaseStringChars(text,chars);++text_calls;
}
void finish_text(JNIEnv*,jclass,jlong handle,jstring,jboolean flag,jint cursor){valid=valid&&text_calls==1&&handle==4321&&!flag&&cursor==4;++text_calls;}
void editor_return(JNIEnv*,jclass,jlong handle){valid=valid&&text_calls==1&&handle==4321;++text_calls;}
void editor_done(JNIEnv*,jclass,jlong handle,jstring,jboolean flag,jint cursor){valid=valid&&text_calls==2&&handle==4321&&flag&&cursor==4;++text_calls;}
int asset_calls=0;bool asset_throws=false;
int stage=0,fail_stage=-1;void* window=nullptr;jobject activity=nullptr;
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
void attach(JNIEnv* e,jobject self,jlong h,jobject input){
    valid=valid&&e->IsSameObject(self,activity)&&h==1234&&input;
    e->CallVoidMethod(input,e->GetMethodID(e->GetObjectClass(input),"restartInput","()V"));
}
void setup_assets(JNIEnv* e,jclass cls,jobject assets){
    ++asset_calls;
    auto resources=e->CallObjectMethod(activity,e->GetMethodID(e->GetObjectClass(activity),"getResources","()Landroid/content/res/Resources;"));
    auto expected=e->CallObjectMethod(resources,e->GetMethodID(e->GetObjectClass(resources),"getAssets","()Landroid/content/res/AssetManager;"));
    valid=valid&&e->IsSameObject(assets,expected)&&e->IsSameObject(cls,e->FindClass("com/roblox/client/JNIAAssetManagerSetup"));
    if(asset_throws)e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected asset setup error");
}
#ifdef CORDIAL_ORBIS
const char* storage_files="/app0";
const char* storage_cache="/data";
const char* storage_external="/data/storage-external";
#else
const char* storage_files="/";
const char* storage_cache="/tmp";
const char* storage_external="/dev";
#endif
int storage_stage=0,storage_fail=-1;
void storage_step(JNIEnv* e,int expected){valid=valid&&storage_stage==expected;++storage_stage;if(storage_fail==expected)e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected storage error");}
void storage_string(JNIEnv* e,jstring value,const char* expected){auto p=e->GetStringUTFChars(value,nullptr);valid=valid&&p&&!std::strcmp(p,expected);e->ReleaseStringUTFChars(value,p);}
void files_dir(JNIEnv* e,jclass c,jstring s){valid=valid&&e->IsSameObject(c,e->FindClass("com/roblox/engine/jni/NativeSettingsInterface"));storage_string(e,s,storage_files);storage_step(e,0);}
void cache_dir(JNIEnv* e,jclass,jstring s){storage_string(e,s,storage_cache);storage_step(e,1);}
void external_dir(JNIEnv* e,jclass,jstring s){storage_string(e,s,storage_external);storage_step(e,2);}
void base_dirs(JNIEnv* e,jclass,jstring f,jstring c){storage_string(e,f,storage_files);storage_string(e,c,storage_cache);storage_step(e,3);}
void storage_init(JNIEnv* e,jobject self,jobject assets,jstring f,jstring c){
    auto cls=e->FindClass("com/roblox/client/LocalStorageManager");
    valid=valid&&self&&!e->IsSameObject(self,cls)&&e->IsSameObject(e->GetObjectClass(self),cls);
    auto available=e->GetMethodID(cls,"getAllocatableBytes","()J");
    valid=valid&&available&&e->CallLongMethod(self,available)>0&&!e->ExceptionCheck();
    auto res=e->CallObjectMethod(activity,e->GetMethodID(e->GetObjectClass(activity),"getResources","()Landroid/content/res/Resources;"));
    auto expected=e->CallObjectMethod(res,e->GetMethodID(e->GetObjectClass(res),"getAssets","()Landroid/content/res/AssetManager;"));valid=valid&&e->IsSameObject(assets,expected);
    storage_string(e,f,storage_files);storage_string(e,c,storage_cache);storage_step(e,4);
}
std::array<void*,5> storage_exports(){return {reinterpret_cast<void*>(files_dir),reinterpret_cast<void*>(cache_dir),reinterpret_cast<void*>(external_dir),reinterpret_cast<void*>(base_dirs),reinterpret_cast<void*>(storage_init)};}
int params_calls=0,app_calls=0;bool params_error=false,app_error=false;
void check_content(JNIEnv* e,jobject p){
    auto c=e->GetObjectClass(p);auto platform=e->CallObjectMethod(p,e->GetMethodID(c,"platformParams","()Lcom/roblox/engine/jni/model/PlatformParams;"));
    auto pc=e->GetObjectClass(platform);auto path=(jstring)e->GetObjectField(platform,e->GetFieldID(pc,"assetFolderPath","Ljava/lang/String;"));
    auto text=e->GetStringUTFChars(path,nullptr);valid=valid&&text&&!std::strcmp(text,"/");e->ReleaseStringUTFChars(path,text);
}
void init_params(JNIEnv* e,jobject self,jobject p){
    if(params_error){++params_calls;e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected InitParams error");return;}
    ++params_calls;valid=valid&&e->IsSameObject(self,activity);check_content(e,p);
    auto c=e->GetObjectClass(p);auto device=e->CallObjectMethod(p,e->GetMethodID(c,"deviceParams","()Lcom/roblox/engine/jni/model/DeviceParams;"));
    auto dc=e->GetObjectClass(device);valid=valid&&e->GetIntField(device,e->GetFieldID(dc,"displayPhysicalWidthPixels","I"))==640;
    valid=valid&&!e->CallBooleanMethod(p,e->GetMethodID(c,"isVrDevice","()Z"))&&!e->ExceptionCheck();
}
int prep_stage=0,prep_fail=-1;
void prep(JNIEnv* e,jclass cls,int expected){
    valid=valid&&prep_stage==expected&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"));++prep_stage;
    if(prep_fail==expected)e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected preparation error");
}
void post_settings(JNIEnv* e,jclass cls,jobject history){
    auto c=e->GetObjectClass(history);valid=valid&&e->CallIntMethod(history,e->GetMethodID(c,"size","()I"))==0&&e->CallBooleanMethod(history,e->GetMethodID(c,"isEmpty","()Z"));
    e->CallObjectMethod(history,e->GetMethodID(c,"get","(I)Ljava/lang/Object;"),0);valid=valid&&e->ExceptionCheck();e->ExceptionClear();prep(e,cls,0);
}
void game_global(JNIEnv* e,jclass cls){prep(e,cls,1);}
void update_adapter(JNIEnv* e,jclass cls){prep(e,cls,2);}
void bridge_init(JNIEnv* e,jclass cls,jobject params){check_content(e,params);prep(e,cls,3);}
void bridge_lua(JNIEnv* e,jclass cls){prep(e,cls,4);}
void foreground(JNIEnv* e,jclass cls,jboolean background,jstring context){
    auto text=e->GetStringUTFChars(context,nullptr);valid=valid&&!background&&text&&!std::strcmp(text,"ASMA.start");e->ReleaseStringUTFChars(context,text);prep(e,cls,5);
}
std::array<void*,6> preparation(){return {reinterpret_cast<void*>(post_settings),reinterpret_cast<void*>(game_global),reinterpret_cast<void*>(update_adapter),reinterpret_cast<void*>(bridge_init),reinterpret_cast<void*>(bridge_lua),reinterpret_cast<void*>(foreground)};}
bool prepare(ActivityBoundary& c){return c.prepare_app(preparation());}
void start_app(JNIEnv* e,jclass cls,jobject p){
    if(app_error){++app_calls;e->ThrowNew(e->FindClass("java/lang/Throwable"),"injected AppBridge error");return;}
    ++app_calls;valid=valid&&stage==6&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"));check_content(e,p);
    auto c=e->GetObjectClass(p);auto surface=e->CallObjectMethod(p,e->GetMethodID(c,"surface","()Landroid/view/Surface;"));
    auto from=reinterpret_cast<void*(*)(JNIEnv*,jobject)>(window_symbols().at("ANativeWindow_fromSurface"));
    auto peer=from(e,surface);valid=valid&&peer==window;if(peer)cordial_window_release(peer);e->DeleteLocalRef(surface);
    valid=valid&&e->CallLongMethod(p,e->GetMethodID(c,"appUserId","()J"))==0&&!e->ExceptionCheck();
}
int surface_update_calls=0;
void update_surface_app_cb(JNIEnv* e,jclass cls,jobject surf,jobject params){
    ++surface_update_calls;
    valid=valid&&e->IsSameObject(cls,e->FindClass("com/roblox/engine/jni/NativeGLInterface"));
    auto from=reinterpret_cast<void*(*)(JNIEnv*,jobject)>(window_symbols().at("ANativeWindow_fromSurface"));
    auto peer=from(e,surf);valid=valid&&peer==window;if(peer)cordial_window_release(peer);
    auto pc=e->GetObjectClass(params);
    auto path=(jstring)e->GetObjectField(params,e->GetFieldID(pc,"assetFolderPath","Ljava/lang/String;"));
    auto bytes=e->GetStringUTFChars(path,nullptr);valid=valid&&bytes&&!std::strcmp(bytes,"/");e->ReleaseStringUTFChars(path,bytes);
    e->DeleteLocalRef(path);
}
void update_surface_game_cb(JNIEnv* e,jclass cls,jobject surf,jobject params,jobject act){
    update_surface_app_cb(e,cls,surf,params);
    valid=valid&&act&&e->IsInstanceOf(act,e->FindClass("android/app/Activity"));
}
void focus(JNIEnv* e,jobject s,jlong h,jboolean focused){step(e,s,h,focused?5:6);}
void pause(JNIEnv* e,jobject s,jlong h){step(e,s,h,7);}
void destroy_surface(JNIEnv* e,jobject s,jlong h){step(e,s,h,8);}
void stop(JNIEnv* e,jobject s,jlong h){step(e,s,h,9);}
void terminate(JNIEnv* e,jobject s,jlong h){step(e,s,h,10);}
JNINativeMethod teardown[]={
 {const_cast<char*>("onPauseNative"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(pause)},
 {const_cast<char*>("onSurfaceDestroyedNative"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(destroy_surface)},
 {const_cast<char*>("onStopNative"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(stop)},
 {const_cast<char*>("terminateNativeCode"),const_cast<char*>("(J)V"),reinterpret_cast<void*>(terminate)}};
jlong init(JNIEnv* e,jobject self,jstring a,jstring b,jstring c,jobject assets,jbyteArray saved,jobject cfg){
    activity=self;valid=valid&&assets&&cfg&&!saved;
    for(auto pair:{std::make_pair(a,"/internal"),std::make_pair(b,"/obb"),std::make_pair(c,"/external")}){
        auto bytes=e->GetStringUTFChars(pair.first,nullptr);valid=valid&&bytes&&!std::strcmp(bytes,pair.second);e->ReleaseStringUTFChars(pair.first,bytes);
    }
    auto cc=e->GetObjectClass(cfg);valid=valid&&e->GetIntField(cfg,e->GetFieldID(cc,"screenWidthDp","I"))==640;
    auto field=e->GetFieldID(cc,"locale","Ljava/util/Locale;");valid=valid&&field;
    auto locale=e->GetObjectField(cfg,field);auto lc=e->GetObjectClass(locale);
    for(auto pair:{std::make_pair("getLanguage","sv"),std::make_pair("getCountry","SE"),std::make_pair("getScript",""),std::make_pair("getVariant",""),std::make_pair("toString","sv_SE")}){
        auto str=(jstring)e->CallObjectMethod(locale,e->GetMethodID(lc,pair.first,"()Ljava/lang/String;"));
        auto bytes=e->GetStringUTFChars(str,nullptr);valid=valid&&bytes&&!std::strcmp(bytes,pair.second);e->ReleaseStringUTFChars(str,bytes);e->DeleteLocalRef(str);
    }
    auto list=e->CallObjectMethod(cfg,e->GetMethodID(cc,"getLocales","()Landroid/os/LocaleList;"));auto ll=e->GetObjectClass(list);
    valid=valid&&e->CallIntMethod(list,e->GetMethodID(ll,"size","()I"))==1&&!e->CallBooleanMethod(list,e->GetMethodID(ll,"isEmpty","()Z"));
    auto get=e->GetMethodID(ll,"get","(I)Ljava/util/Locale;");valid=valid&&e->IsSameObject(locale,e->CallObjectMethod(list,get,0));
    for(int index:{-1,1}){
        valid=valid&&!e->CallObjectMethod(list,get,index)&&e->ExceptionCheck();
        auto error=e->ExceptionOccurred();valid=valid&&e->IsSameObject(e->GetObjectClass(error),e->FindClass("java/lang/IndexOutOfBoundsException"));e->ExceptionClear();
    }
    auto resources=e->CallObjectMethod(self,e->GetMethodID(e->GetObjectClass(self),"getResources","()Landroid/content/res/Resources;"));
    auto rc=e->GetObjectClass(resources);
    valid=valid&&e->IsSameObject(cfg,e->CallObjectMethod(resources,e->GetMethodID(rc,"getConfiguration","()Landroid/content/res/Configuration;")));
    valid=valid&&e->IsSameObject(assets,e->CallObjectMethod(resources,e->GetMethodID(rc,"getAssets","()Landroid/content/res/AssetManager;")));
    auto metrics=e->CallObjectMethod(resources,e->GetMethodID(rc,"getDisplayMetrics","()Landroid/util/DisplayMetrics;"));auto mc=e->GetObjectClass(metrics);
    valid=valid&&e->GetIntField(metrics,e->GetFieldID(mc,"widthPixels","I"))==640&&e->GetIntField(metrics,e->GetFieldID(mc,"heightPixels","I"))==360&&e->GetFloatField(metrics,e->GetFieldID(mc,"density","F"))==1;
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
    {GameInputSeed seed;
     CHECK(!seed.due(0,0,100));CHECK(seed.due(1,0,100));
     CHECK(!seed.due(1,0,100));CHECK(!seed.due(1,0,349));CHECK(seed.due(1,0,350));
     CHECK(seed.due(1,0,8100));CHECK(!seed.due(1,0,8350));CHECK(!seed.due(1,0,90000));
     CHECK(seed.due(1,1,90000));CHECK(seed.due(1,1,91000));CHECK(!seed.due(1,1,91000));
     CHECK(!seed.due(1,1,98250));CHECK(seed.due(2,1,100000));
     CHECK(!seed.due(2,1,99999));
     GameInputSeed slow(120000);CHECK(slow.due(1,0,0));
     CHECK(slow.due(1,0,90000));CHECK(!slow.due(1,0,90000));
     CHECK(slow.due(1,0,120000));CHECK(!slow.due(1,0,120250));
     CHECK(slow.due(1,1,130000));CHECK(!slow.due(1,1,250250));}

    {
        GameplayPad pad;
        int keys[10]={},count=0;
        auto send=[&](bool down,int code){keys[count++]=down?code:-code;return true;};
        CHECK(pad.keys(0x100,255,0,send)&&count==3&&keys[0]==17&&keys[1]==32&&keys[2]==18);
        CHECK(pad.keys(0x100,255,0,send)&&count==3);
        CHECK(pad.keys(0x8000,128,128,send)&&count==7&&keys[3]==-17&&keys[4]==-32&&keys[5]==57&&keys[6]==-18);
        CHECK(pad.keys(0,128,128,send)&&count==8&&keys[7]==-57);
        CHECK(pad.keys(0x0002,128,128,send)&&count==9&&keys[8]==42);
        CHECK(pad.keys(0x0002,128,128,send)&&count==9);
        CHECK(pad.keys(0,128,128,send)&&count==10&&keys[9]==-42);
        CHECK(GameplayPad::look(128)==0&&GameplayPad::look(200)>.5f&&GameplayPad::look(0)==-1);
        PadPointer p;auto c=p.update(true,0,128,128,.1f);CHECK(!c.moved&&!c.click_changed);
        c=p.update(true,0x4000,128,128,.1f);CHECK(c.click_changed&&c.click);
        c=p.update(true,0x4000,128,128,.1f);CHECK(!c.click_changed);
        c=p.update(false,0x4000,0,0,.1f);CHECK(c.click_changed&&!c.click&&!c.moved);
        c=p.update(true,0x20,128,128,.1f);CHECK(c.dx==50&&c.dy==0);
        p.x=1270;c=p.update(true,0,255,128,10);CHECK(c.x==1279&&c.dx==9);
        c=p.update(true,0x2000,128,128,.1f);CHECK(c.back_changed&&c.back);
        c=p.update(false,0,128,128,.1f);CHECK(c.back_changed&&!c.back);
    }

#ifdef CORDIAL_ORBIS
    CHECK(mkdir(storage_external,0700)==0);
#endif
    for(int mode=0;mode<4;++mode){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);CHECK(window);
        stage=0;valid=true;fail_stage=mode==2?1:-1;int bootstraps=0;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[&]{++bootstraps;return mode!=1;},"sv","SE");
            CHECK(cordial_window_references(window)==2&&!context.start());
    {
        auto env=vm.GetEnv();register_app_params(env.get());
        for(const char* api:{"","26","33"}){
            auto p=*api?make_init_params(env.get(),"/",640,480,api):make_init_params(env.get(),"/",640,480);
            auto c=e->GetObjectClass(p);auto d=e->CallObjectMethod(p,e->GetMethodID(c,"deviceParams","()Lcom/roblox/engine/jni/model/DeviceParams;"));CHECK(d);
            auto value=(jstring)e->GetObjectField(d,e->GetFieldID(e->GetObjectClass(d),"osVersion","Ljava/lang/String;"));CHECK(value);
            const char* bytes=e->GetStringUTFChars(value,nullptr);CHECK(bytes);bool equal=!std::strcmp(bytes,api);e->ReleaseStringUTFChars(value,bytes);CHECK(equal);
        }
        // The comparison must reach JNI objects, not just a host config struct.
        cordial_identity_diagnostic.configure("2.742.0.1059",31935);
        auto sample=make_init_params(env.get(),"/",1280,720,"33");
        auto sc=e->GetObjectClass(sample);
        auto ua=(jstring)e->CallObjectMethod(sample,e->GetMethodID(sc,"userAgent","()Ljava/lang/String;"));
        const char* u=e->GetStringUTFChars(ua,nullptr);CHECK(u&&std::string(u)==cordial_identity_diagnostic.user_agent(1280,720));e->ReleaseStringUTFChars(ua,u);
        auto sd=e->CallObjectMethod(sample,e->GetMethodID(sc,"deviceParams","()Lcom/roblox/engine/jni/model/DeviceParams;"));auto dc=e->GetObjectClass(sd);
        CHECK(e->GetIntField(sd,e->GetFieldID(dc,"deviceTotalMemoryMB","I"))==8192);
        auto sp=e->CallObjectMethod(sample,e->GetMethodID(sc,"platformParams","()Lcom/roblox/engine/jni/model/PlatformParams;"));auto pc=e->GetObjectClass(sp);
        CHECK(e->GetBooleanField(sp,e->GetFieldID(pc,"isMouseDevice","Z"))&&e->GetIntField(sp,e->GetFieldID(pc,"viewportWidthMm","I"))==338);
        CHECK(!e->GetBooleanField(sample,e->GetFieldID(sc,"isTablet","Z")));
        cordial_identity_diagnostic.configure("2.748.0.1527",8192,true);
        auto android_sample=make_init_params(env.get(),"/",1280,720,"33");
        auto aua=(jstring)e->CallObjectMethod(android_sample,e->GetMethodID(sc,"userAgent","()Ljava/lang/String;"));
        const char* au=e->GetStringUTFChars(aua,nullptr);
        CHECK(au&&std::string(au)==cordial_identity_diagnostic.user_agent(1280,720)&&std::strstr(au,"ROBLOX Android App 2.748.1527 Tablet Hybrid()")&&std::strstr(au,"; Cordial; 33)"));
        e->ReleaseStringUTFChars(aua,au);
        CHECK(e->GetBooleanField(android_sample,e->GetFieldID(sc,"isTablet","Z")));
        CHECK(!e->ExceptionCheck());cordial_identity_diagnostic={};
        for(const char* api:{"8.0",static_cast<const char*>(nullptr)}){
            bool rejected=false;try{make_init_params(env.get(),"/",640,480,api);}catch(const std::exception&){rejected=true;}CHECK(rejected);
        }
    }

            auto type=e->FindClass("androidx/core/view/WindowInsetsCompat$Type");CHECK(type);
            const char* types[]={"statusBars","navigationBars","captionBar","ime","systemGestures","mandatorySystemGestures","tappableElement","displayCutout","systemBars"};
            const int masks[]={1,2,4,8,16,32,64,128,7};
            for(int n=0;n<9;++n){auto method=e->GetStaticMethodID(type,types[n],"()I");CHECK(method&&e->CallStaticIntMethod(type,method)==masks[n]);}
            CHECK(!context.initialize(nullptr,"/internal","/obb","/external")&&bootstraps==0);
            const bool initialized=context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external");
            CHECK(bootstraps==1&&valid);
            if(mode==1){CHECK(!initialized&&e->ExceptionCheck()&&!context.start()&&stage==0);e->ExceptionClear();}
            else {
                asset_calls=0;asset_throws=false;
                CHECK(!context.initialize_assets(nullptr)&&asset_calls==0);
                CHECK(context.initialize_assets(reinterpret_cast<void*>(setup_assets))&&asset_calls==1&&valid);
                CHECK(!context.initialize_assets(reinterpret_cast<void*>(setup_assets))&&asset_calls==1);
                if(mode==0){
                    storage_stage=0;auto storage=storage_exports();auto incomplete=storage;incomplete[4]=nullptr;
                    CHECK(!context.configure_storage(incomplete,storage_files,storage_cache,storage_external)&&storage_stage==0);
                    CHECK(!context.configure_storage(storage,"/does-not-exist-cordial",storage_cache,storage_external)&&storage_stage==0);
                    CHECK(context.configure_storage(storage,storage_files,storage_cache,storage_external)&&storage_stage==5&&valid);
                    CHECK(!context.configure_storage(storage,storage_files,storage_cache,storage_external)&&storage_stage==5);

                    params_calls=app_calls=0;vm.GetEnv()->GetClass("com/roblox/engine/jni/NativeGLInterface");
                    CHECK(!context.start_app(reinterpret_cast<void*>(start_app))&&app_calls==0);
                    CHECK(!context.set_app_params(reinterpret_cast<void*>(init_params),"/missing-cordial-content")&&params_calls==0);
                    CHECK(context.set_app_params(reinterpret_cast<void*>(init_params),"/")&&params_calls==1&&valid);
                    CHECK(!context.set_app_params(reinterpret_cast<void*>(init_params),"/")&&params_calls==1);
                }

                CHECK(initialized&&context.handle()==1234&&!e->ExceptionCheck());
                CHECK(!context.start()&&stage==0);
                auto cls=e->FindClass("com/google/androidgamesdk/GameActivity");
                auto helper=e->CallObjectMethod(activity,e->GetMethodID(cls,"getNativeHelper","()Lcom/roblox/client/startup/NativeHelper;"));CHECK(helper);
                auto hc=e->GetObjectClass(helper);e->CallVoidMethod(helper,e->GetMethodID(hc,"gameActivity_onFlagsFailed","()V"));
                unsigned char bytes[]={1,2,3};auto buffer=e->NewDirectByteBuffer(bytes,3);
                e->CallVoidMethod(helper,e->GetMethodID(hc,"gameActivity_onFlagsLoaded","(Ljava/nio/ByteBuffer;)V"),buffer);
                e->CallVoidMethod(helper,e->GetMethodID(hc,"gameActivity_onAppReady","(Ljava/lang/String;)V"),e->NewStringUTF("fixture-stage"));
                e->CallVoidMethod(helper,e->GetMethodID(e->GetObjectClass(helper),"gameActivity_onGameLoaded","(J)V"),jlong(42));
                e->CallVoidMethod(helper,e->GetMethodID(e->GetObjectClass(helper),"gameActivity_onScreenOrientationChanged","(IZ)V"),jint(4),jboolean(1));
                CHECK(!e->ExceptionCheck());
                CHECK(!context.helper_snapshot().experience_active);
                e->CallVoidMethod(helper,e->GetMethodID(hc,"gameActivity_onExperienceStart","()V"));
                CHECK(!e->ExceptionCheck());
                auto notification=context.helper_snapshot();CHECK(notification.experience_started==1);CHECK(notification.game_loaded==1&&notification.place_id==42&&notification.orientation_changes==1&&notification.orientation==4&&notification.orientation_locked);CHECK(notification.flags_failed==1&&notification.flags_loaded==1&&notification.flag_bytes==3&&notification.app_ready=="fixture-stage");
                CHECK(notification.experience_active);
                auto stop=e->GetMethodID(hc,"gameActivity_onExperienceStop","(D)V");CHECK(stop);
                e->CallVoidMethod(helper,stop,jdouble(42.5));
                CHECK(!e->ExceptionCheck()&&!context.helper_snapshot().experience_active);
                e->CallVoidMethod(helper,e->GetMethodID(hc,"gameActivity_onExperienceStart","()V"));
                notification=context.helper_snapshot();
                CHECK(!e->ExceptionCheck()&&notification.experience_active&&notification.experience_started==2);
                auto setter=e->GetMethodID(cls,"setImeEditorInfoFields","(III)V");CHECK(setter);
                CHECK(context.editor_snapshot().generation==0);
                auto connection=context.input_connection();auto conclass=e->GetObjectClass(connection);
                auto stateclass=e->FindClass("com/google/androidgamesdk/gametextinput/State");
                auto state=make_text_state(vm.GetEnv().get(),EditorSnapshot{});CHECK(state);
                e->SetObjectField(state,e->GetFieldID(stateclass,"text","Ljava/lang/String;"),e->NewStringUTF("åäö"));
                e->SetIntField(state,e->GetFieldID(stateclass,"selectionStart","I"),1);e->SetIntField(state,e->GetFieldID(stateclass,"selectionEnd","I"),3);
                auto set=e->GetMethodID(conclass,"setState","(Lcom/google/androidgamesdk/gametextinput/State;)V");CHECK(set);
                e->CallVoidMethod(connection,set,state);
                auto snapshot=context.editor_snapshot();CHECK(snapshot.text=="åäö"&&snapshot.selectionStart==1&&snapshot.selectionEnd==3&&snapshot.composingStart==-1);
                e->CallVoidMethod(connection,set,(jobject)nullptr);CHECK(e->ExceptionCheck());e->ExceptionClear();
                e->CallVoidMethod(connection,e->GetMethodID(conclass,"setSoftKeyboardActive","(ZI)V"),JNI_TRUE,4);
                e->CallVoidMethod(connection,e->GetMethodID(conclass,"restartInput","()V"));snapshot=context.editor_snapshot();CHECK(snapshot.keyboard_requested&&snapshot.keyboard_flags==4&&snapshot.restart_requests==1&&snapshot.generation==3);
                e->CallVoidMethod(activity,setter,17,-6,8192);
                auto editor=context.editor_snapshot();CHECK(editor.generation==4&&editor.fields[0]==17&&editor.fields[1]==-6&&editor.fields[2]==8192);
                e->CallVoidMethod(activity,setter,0,0,0);editor=context.editor_snapshot();CHECK(editor.generation==5&&!editor.fields[0]&&!editor.fields[1]&&!editor.fields[2]);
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
                CHECK(!context.attach_input());
                JNINativeMethod im={const_cast<char*>("setInputConnectionNative"),const_cast<char*>("(JLcom/google/androidgamesdk/gametextinput/InputConnection;)V"),reinterpret_cast<void*>(attach)};
                CHECK(e->RegisterNatives(cls,&im,1)==0&&context.attach_input()&&!context.attach_input());
                CHECK(context.editor_snapshot().restart_requests==2&&valid);
                if(mode==3){
                    e->CallVoidMethod(activity,e->GetMethodID(cls,"finish","()V"));
                    CHECK(context.finish_requested()&&!context.start()&&stage==0);
                }
                else if(mode==2){CHECK(!context.start()&&stage==2&&e->ExceptionCheck());e->ExceptionClear();CHECK(!context.start()&&stage==2);}
                else {CHECK(context.start()&&stage==6&&valid);CHECK(!context.start()&&stage==6);
                    prep_stage=0;CHECK(!context.start_app(reinterpret_cast<void*>(start_app))&&app_calls==0);
                    auto missing=preparation();missing[4]=nullptr;CHECK(!context.prepare_app(missing)&&prep_stage==0);
                    unsigned restored=0;CHECK(context.prepare_app(preparation(),[&]{++restored;return prep_stage==4;})&&restored==1&&prep_stage==6&&valid);CHECK(!prepare(context)&&prep_stage==6);
                    CHECK(!context.update_surfaces(reinterpret_cast<void*>(update_surface_app_cb),reinterpret_cast<void*>(update_surface_game_cb)));
                    CHECK(context.start_app(reinterpret_cast<void*>(start_app))&&app_calls==1&&valid);
                    surface_update_calls=0;
                    CHECK(context.update_surfaces(reinterpret_cast<void*>(update_surface_app_cb),reinterpret_cast<void*>(update_surface_game_cb))&&surface_update_calls==2&&valid);
                    std::array<void*,3> inputs{reinterpret_cast<void*>(pointer_move),reinterpret_cast<void*>(pointer_click),reinterpret_cast<void*>(pointer_back)};
                    pointer_calls=0;CHECK(!context.pointer_input({},20,30,2,3,true,1,0)&&pointer_calls==0);
                    CHECK(context.pointer_input(inputs,20,30,2,3,true,1,0)&&pointer_calls==3&&valid);
                    pointer_calls=0;pointer_throw=true;CHECK(!context.pointer_input(inputs,20,30,2,3,true,1,0)&&pointer_calls==1&&e->ExceptionCheck());e->ExceptionClear();pointer_throw=false;

                    auto wheel=reinterpret_cast<void*>(pointer_wheel);wheel_calls=0;
                    CHECK(!context.wheel_input(nullptr,20,30,-1)&&wheel_calls==0);
                    CHECK(context.wheel_input(wheel,20,30,-1)&&wheel_calls==1&&valid);
                    wheel_throw=true;
                    CHECK(!context.wheel_input(wheel,20,30,-1)&&wheel_calls==2&&e->ExceptionCheck());
                    CHECK(!context.wheel_input(wheel,20,30,-1)&&wheel_calls==2);
                    e->ExceptionClear();wheel_throw=false;
                    auto key=reinterpret_cast<void*>(movement_key);key_calls=0;
                    CHECK(!context.key_input(nullptr,true,17)&&!context.key_input(key,true,0)&&!context.key_input(key,true,256)&&key_calls==0);
                    CHECK(context.key_input(key,true,17)&&context.key_input(key,false,17)&&key_calls==2&&valid);
                    key_throw=true;CHECK(!context.key_input(key,false,17)&&e->ExceptionCheck());
                    e->ExceptionClear();key_throw=false;

                    using E=GamepadEvent;
                    GamepadExports api{reinterpret_cast<void*>(gamepad_connect),reinterpret_cast<void*>(gamepad_disconnect),
                        reinterpret_cast<void*>(gamepad_button),reinterpret_cast<void*>(gamepad_axis),
                        reinterpret_cast<void*>(gamepad_key),reinterpret_cast<void*>(gamepad_motion)};
                    auto partial=api;partial.supported_motion=nullptr;gamepad_calls=0;
                    CHECK(!context.gamepad_input(partial,{E::Connect})&&gamepad_calls==0);
                    CHECK(context.gamepad_input(api,{E::Connect}));
                    CHECK(context.gamepad_input(api,{E::SupportedKey,96}));
                    CHECK(context.gamepad_input(api,{E::SupportedMotion,11}));
                    CHECK(context.gamepad_input(api,{E::Button,96,1}));
                    CHECK(context.gamepad_input(api,{E::Button,96,0}));
                    CHECK(context.gamepad_input(api,{E::Axis,11,0,-.25f,.5f,0}));
                    CHECK(context.gamepad_input(api,{E::Disconnect})&&gamepad_calls==7&&valid);
                    gamepad_throw=true;
                    CHECK(!context.gamepad_input(api,{E::Connect})&&e->ExceptionCheck()&&gamepad_calls==8);
                    CHECK(!context.gamepad_input(api,{E::Connect})&&gamepad_calls==8);
                    e->ExceptionClear();gamepad_throw=false;

                    auto tc=e->FindClass("com/roblox/engine/jni/model/NativeTextBoxInfo");CHECK(tc);
                    auto ctor=e->GetMethodID(tc,"<init>","(FFFFFZIIIIIIZZZ)V");CHECK(ctor);
                    auto show=e->GetMethodID(hc,"gameActivity_showKeyboard","(JZ[BLcom/roblox/engine/jni/model/NativeTextBoxInfo;)V");
                    auto hide=e->GetMethodID(hc,"gameActivity_hideKeyboard","()V");CHECK(show&&hide);
                    auto bytes=e->NewByteArray(3);jbyte data[3]={'a','b',0};e->SetByteArrayRegion(bytes,0,3,data);
                    for(int type:{0,5,9,10}){
                        auto spec=e->NewObject(tc,ctor,0.,0.,0.,0.,0.,0,0,0,0,0,type,0,0,0,0);CHECK(spec);
                        e->CallVoidMethod(helper,show,jlong(4321),0,bytes,spec);CHECK(!e->ExceptionCheck());
                        auto focus=context.textbox_snapshot();CHECK(focus.requested&&focus.handle==4321&&focus.text=="ab"&&focus.password==(type!=0));
                        text_calls=0;CHECK(!context.finish_text((void*)sync_text,(void*)finish_text,999,u"test")&&!text_calls);
                        CHECK(context.finish_text((void*)sync_text,(void*)finish_text,4321,u"A\u00e5\U0001f680")&&text_calls==2&&valid);
                        text_calls=0;
                        CHECK(context.finish_text((void*)sync_text,(void*)editor_done,4321,u"A\u00e5\U0001f680",(void*)editor_return)&&text_calls==3&&valid);
                        e->CallVoidMethod(helper,hide);CHECK(!context.textbox_snapshot().requested&&context.textbox_snapshot().text.empty());
                        CHECK(!context.finish_text((void*)sync_text,(void*)finish_text,4321,u"x"));
                        e->DeleteLocalRef(spec);
                    }
                    e->DeleteLocalRef(bytes);
                    CHECK(!context.start_app(reinterpret_cast<void*>(start_app))&&app_calls==1);
                }
            }
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);CHECK(!cordial_window_references(window));
    }
    {
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);
        ActivityBoundary context(vm.GetEnv().get(),window,[]{return true;},"sv","SE");valid=true;
        CHECK(!context.initialize_assets(reinterpret_cast<void*>(setup_assets)));
        CHECK(context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external"));
        asset_calls=0;asset_throws=true;
        CHECK(!context.initialize_assets(reinterpret_cast<void*>(setup_assets))&&e->ExceptionCheck()&&asset_calls==1&&valid);
        e->ExceptionClear();CHECK(!context.initialize_assets(reinterpret_cast<void*>(setup_assets))&&asset_calls==1&&!context.start());
        cordial_window_release(window);
    }
    for(bool fail_params:{true,false}){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);
        stage=0;fail_stage=-1;valid=true;asset_throws=false;params_error=fail_params;app_error=!fail_params;params_calls=app_calls=0;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[]{return true;},"sv","SE");
            vm.GetEnv()->GetClass("com/roblox/engine/jni/NativeGLInterface");
            CHECK(context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external"));
            CHECK(context.initialize_assets(reinterpret_cast<void*>(setup_assets)));
            bool result=context.set_app_params(reinterpret_cast<void*>(init_params),"/");
            CHECK(result!=fail_params&&params_calls==1);
            if(fail_params){CHECK(e->ExceptionCheck());e->ExceptionClear();CHECK(!context.set_app_params(reinterpret_cast<void*>(init_params),"/")&&!context.start());}
            else {
                CHECK(e->RegisterNatives(e->GetObjectClass(activity),methods,6)==0&&context.start());
                prep_stage=0;CHECK(prepare(context)&&prep_stage==6);
                CHECK(!context.start_app(reinterpret_cast<void*>(start_app))&&e->ExceptionCheck()&&app_calls==1);e->ExceptionClear();
                CHECK(!context.start_app(reinterpret_cast<void*>(start_app))&&app_calls==1);
            }
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);
    }
    params_error=app_error=false;
    for(prep_fail=0;prep_fail<6;++prep_fail){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);
        stage=prep_stage=0;valid=true;asset_throws=false;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[]{return true;},"sv","SE");vm.GetEnv()->GetClass("com/roblox/engine/jni/NativeGLInterface");
            CHECK(context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external")&&context.initialize_assets(reinterpret_cast<void*>(setup_assets)));
            CHECK(context.set_app_params(reinterpret_cast<void*>(init_params),"/"));
            CHECK(e->RegisterNatives(e->GetObjectClass(activity),methods,6)==0&&context.start());
            CHECK(!prepare(context)&&e->ExceptionCheck()&&prep_stage==prep_fail+1&&valid);e->ExceptionClear();
            CHECK(!prepare(context)&&!context.start_app(reinterpret_cast<void*>(start_app))&&prep_stage==prep_fail+1);
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);
    }
    prep_fail=-1;
    params_error=app_error=false;
    for(storage_fail=0;storage_fail<5;++storage_fail){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;window=cordial_window_create(640,360,&owner);valid=true;asset_throws=false;storage_stage=0;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[]{return true;},"sv","SE");
            CHECK(context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external")&&context.initialize_assets(reinterpret_cast<void*>(setup_assets)));
            CHECK(!context.configure_storage(storage_exports(),storage_files,storage_cache,storage_external)&&e->ExceptionCheck()&&valid&&storage_stage==storage_fail+1);e->ExceptionClear();
            CHECK(!context.configure_storage(storage_exports(),storage_files,storage_cache,storage_external)&&!context.start());
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);
    }
    storage_fail=-1;
    for(int failure=-1;failure<5;++failure){
        jnivm::VM vm(false,true);auto* e=vm.GetJNIEnv();int owner;
        window=cordial_window_create(640,360,&owner);stage=0;fail_stage=-1;valid=true;
        {
            ActivityBoundary context(vm.GetEnv().get(),window,[]{return true;},"sv","SE");
            CHECK(!context.stop());
            CHECK(context.initialize(reinterpret_cast<void*>(init),"/internal","/obb","/external"));
            CHECK(!context.stop());
            auto cls=e->GetObjectClass(activity);
            CHECK(e->RegisterNatives(cls,methods,6)==0&&context.start()&&stage==6);
            CHECK(!context.stop()&&stage==6); // No callbacks before complete preflight.
            CHECK(e->RegisterNatives(cls,teardown,3)==0&&!context.stop()&&stage==6);
            auto wrong=teardown[3];wrong.signature=const_cast<char*>("(JZ)V");
            CHECK(e->RegisterNatives(cls,&wrong,1)==0&&!context.stop()&&stage==6);
            CHECK(e->RegisterNatives(cls,teardown+3,1)==0);
            e->ThrowNew(e->FindClass("java/lang/Throwable"),"pending teardown error");
            CHECK(!context.stop()&&stage==6);e->ExceptionClear();
            // A requested finish must allow teardown, unlike startup.
            e->CallVoidMethod(activity,e->GetMethodID(cls,"finish","()V"));
            CHECK(context.finish_requested());
            int begins=0,ends=0;context.set_trace([&](const char*,bool begin){if(begin)++begins;else ++ends;});
            fail_stage=failure<0?-1:6+failure;
            bool stopped=context.stop();CHECK(valid&&stopped==(failure<0));
            if(failure<0){CHECK(stage==11&&context.handle()==0&&begins==5&&ends==5);}
            else {CHECK(stage==7+failure&&e->ExceptionCheck()&&begins==failure+1&&ends==failure);e->ExceptionClear();}
            int consumed=stage;CHECK(!context.stop()&&!context.start()&&stage==consumed);
        }
        CHECK(cordial_window_references(window)==1);cordial_window_release(window);
    }
    fail_stage=-1;
    return 0;
}
}
