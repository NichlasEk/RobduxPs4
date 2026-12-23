#include "cordial_identity_diagnostic.h"
#include "session.h"
#include "shared_prefs.h"
// JNI parameter schemas adapted from native/init_params.cpp. Values below
// describe the Orbis diagnostic, not an invented Android device.
#include "app_params.h"
#include "surface.h"
#include <cstring>
using namespace jnivm;
namespace {
std::shared_ptr<String> S(const char* value){return std::make_shared<String>(value);}
class ExitHistory:public Object {
public:
    jint size(){return 0;}
    jboolean isEmpty(){return true;}
    std::shared_ptr<Object> get(jint){throw std::out_of_range("empty process-exit history");}
};
class AndroidActivity:public Object {}; // nullable VR context; VR is disabled
class DeviceParams : public Object {
public:
    std::shared_ptr<String> appBuildVariant, appVersion, country, deviceName, deviceSku;
    std::shared_ptr<String> displayResolution, manufacturer, networkType, osVersion;
    std::shared_ptr<String> socModel, testDeviceName;
    jboolean cpu64Bit = true;
    jboolean isChrome = false;
    jboolean isLowRamDevice = false;
    // Unmeasured memory/physical-size fields stay zero, not fabricated specs.
    jint deviceTotalMemoryMB = 0;
    jint displayPhysicalWidthPixels = 1280;
    jint displayPhysicalHeightPixels = 720;
    jint largeMemoryClass = 0;
    jint memoryClass = 0;
    jlong lowMemoryKillerBackgroundAppThreshold = 0;
    jlong lowMemoryKillerForegroundAppThreshold = 0;


    static void Register(ENV* env) {
        auto c=env->GetClass<DeviceParams>("com/roblox/engine/jni/model/DeviceParams");
#define F(name) c->HookInstance(env, #name, &DeviceParams::name)
        F(appBuildVariant); F(appVersion); F(country); F(deviceName); F(deviceSku);
        F(displayResolution); F(manufacturer); F(networkType); F(osVersion);
        F(socModel); F(testDeviceName); F(cpu64Bit); F(isChrome); F(isLowRamDevice);
        F(deviceTotalMemoryMB); F(displayPhysicalWidthPixels); F(displayPhysicalHeightPixels);
        F(largeMemoryClass); F(memoryClass);
        F(lowMemoryKillerBackgroundAppThreshold); F(lowMemoryKillerForegroundAppThreshold);
#undef F
    }
};
class PlatformParams : public Object {
public:
    std::shared_ptr<String> assetFolderPath;
    jfloat dpiScale = 1.0f;
    jboolean isKeyboardDevice = false;
    jboolean isMouseDevice = false;
    jboolean isTouchDevice = false;
    jint viewportWidthMm = 0;
    jint viewportHeightMm = 0;


    static void Register(ENV* env) {
        auto c=env->GetClass<PlatformParams>("com/roblox/engine/jni/model/PlatformParams");
#define F(name) c->HookInstance(env, #name, &PlatformParams::name)
        F(assetFolderPath); F(dpiScale); F(isKeyboardDevice); F(isMouseDevice);
        F(isTouchDevice); F(viewportWidthMm); F(viewportHeightMm);
#undef F
    }
};
class InitParams : public Object {
public:
    std::shared_ptr<String> baseURL, buildVariant, userAgent;
    std::shared_ptr<DeviceParams> deviceParams;
    std::shared_ptr<PlatformParams> platformParams;
    std::shared_ptr<AndroidActivity> vrContext;
    jboolean isPotato = false;
    jboolean isTablet = false;
    jboolean isVrDevice = false;


    std::shared_ptr<DeviceParams> get_deviceParams(ENV*) { return deviceParams; }
    std::shared_ptr<PlatformParams> get_platformParams(ENV*) { return platformParams; }
    std::shared_ptr<String> get_baseURL(ENV*) { return baseURL; }
    std::shared_ptr<String> get_buildVariant(ENV*) { return buildVariant; }
    std::shared_ptr<String> get_userAgent(ENV*) { return userAgent; }
    jboolean get_isPotato(ENV*) { return isPotato; }
    jboolean get_isTablet(ENV*) { return isTablet; }
    jboolean get_isVrDevice(ENV*) { return isVrDevice; }
    std::shared_ptr<AndroidActivity> get_vrContext(ENV*) { return vrContext; }
    jlong get_pioneerPlaceId(ENV*) { return 0; }


    static void Register(ENV* env) {
        env->GetClass<InitParams>("com/roblox/engine/jni/autovalue/InitParams");
        auto c = env->GetClass("com/roblox/engine/jni/autovalue/InitParams");
#define F(name) c->HookInstance(env, #name, &InitParams::name)
        F(baseURL); F(buildVariant); F(userAgent); F(deviceParams); F(platformParams);
        F(vrContext); F(isPotato); F(isTablet); F(isVrDevice);
#undef F
        // AutoValue exposes the fields through accessors as well, and the engine
        // uses whichever the generated class provided.
#define G(name) c->HookInstanceFunction(env, #name, &InitParams::get_##name)
        G(baseURL); G(buildVariant); G(userAgent); G(deviceParams); G(platformParams);
        G(isPotato); G(isTablet); G(isVrDevice); G(vrContext); G(pioneerPlaceId);
#undef G
    }
};
class StartAppParams : public Object {
public:
    std::shared_ptr<String> appStarterPlace, appStarterScript, selectedTheme, username;
    std::shared_ptr<PlatformParams> platformParams;
    std::shared_ptr<cordial::Surface> surface;
    std::shared_ptr<AndroidActivity> vrContext;
    jlong appUserId = 0;
    jboolean isUnder13 = false;
    jint membershipType = 0;


    std::shared_ptr<PlatformParams> get_platformParams(ENV*) { return platformParams; }
    std::shared_ptr<cordial::Surface> get_surface(ENV*) { return surface; }
    std::shared_ptr<AndroidActivity> get_vrContext(ENV*) { return vrContext; }
    std::shared_ptr<String> get_appStarterPlace(ENV*) { return appStarterPlace; }
    std::shared_ptr<String> get_appStarterScript(ENV*) { return appStarterScript; }
    std::shared_ptr<String> get_selectedTheme(ENV*) { return selectedTheme; }
    std::shared_ptr<String> get_username(ENV*) { return username; }
    jlong get_appUserId(ENV*) { return appUserId; }
    jboolean get_isUnder13(ENV*) { return isUnder13; }
    jint get_membershipType(ENV*) { return membershipType; }


    static void Register(ENV* env) {
        env->GetClass<StartAppParams>("com/roblox/engine/jni/autovalue/StartAppParams");
        auto c = env->GetClass("com/roblox/engine/jni/autovalue/StartAppParams");
#define F(name) c->HookInstance(env, #name, &StartAppParams::name)
        F(appStarterPlace); F(appStarterScript); F(selectedTheme); F(username);
        F(platformParams); F(surface); F(vrContext); F(appUserId); F(isUnder13);
        F(membershipType);
#undef F
#define G(name) c->HookInstanceFunction(env, #name, &StartAppParams::get_##name)
        G(appStarterPlace); G(appStarterScript); G(selectedTheme); G(username);
        G(platformParams); G(surface); G(vrContext); G(appUserId); G(isUnder13);
        G(membershipType);
#undef G
    }
};
}
namespace cordial {
void register_app_params(ENV* env){
    shared_prefs::register_classes(env);
    auto history=env->GetClass<ExitHistory>("java/util/List");
    history->Hook(env,"size",&ExitHistory::size);history->Hook(env,"isEmpty",&ExitHistory::isEmpty);history->Hook(env,"get",&ExitHistory::get);

    auto act=env->GetClass<AndroidActivity>("android/app/Activity");
    act->HookInstanceFunction(env,"getSharedPreferences",&shared_prefs::get_for_object);
    DeviceParams::Register(env);PlatformParams::Register(env);InitParams::Register(env);StartAppParams::Register(env);
}
static std::shared_ptr<PlatformParams> platform(const char* content){
    auto p=std::make_shared<PlatformParams>();p->assetFolderPath=S(content);if(cordial_identity_diagnostic.enabled){p->isKeyboardDevice=true;p->isMouseDevice=true;p->viewportWidthMm=338;p->viewportHeightMm=190;}return p;
}
jobject make_exit_history(ENV* env){return JNITypes<std::shared_ptr<ExitHistory>>::ToJNIType(env,std::make_shared<ExitHistory>());}
jobject make_init_params(ENV* env,const char* content,int width,int height,const char* android_api_diagnostic){
    if(!android_api_diagnostic || (std::strcmp(android_api_diagnostic,"") && std::strcmp(android_api_diagnostic,"26") && std::strcmp(android_api_diagnostic,"33")))throw std::runtime_error("unsupported diagnostic Android API");
    auto p=std::make_shared<InitParams>();p->baseURL=S("https://www.roblox.com/");p->buildVariant=S("development");p->userAgent=S("RobduxPs4/0.1");
    auto d=std::make_shared<DeviceParams>();
    for(auto field:{&d->appVersion,&d->osVersion,&d->socModel,&d->networkType,&d->testDeviceName})*field=S("");
    d->osVersion=S(android_api_diagnostic); // Explicit experiment; empty in the production profile.
    d->appBuildVariant=S("development");d->country=S("US");d->deviceName=S("Cordial PS4");d->deviceSku=S("orbis");d->manufacturer=S("Cordial");
    d->displayResolution=S((std::to_string(width)+"x"+std::to_string(height)).c_str());d->displayPhysicalWidthPixels=width;d->displayPhysicalHeightPixels=height;
    if(cordial_identity_diagnostic.enabled){
        p->buildVariant=S("release");p->userAgent=S(cordial_identity_diagnostic.user_agent(width,height).c_str());
        p->isTablet=cordial_identity_diagnostic.android_profile;
        d->appBuildVariant=S("release");d->appVersion=S(cordial_identity_diagnostic.app_version.c_str());
        d->osVersion=S("33");d->deviceName=S("Cordial");d->deviceSku=S("cordial");d->socModel=S("cordial");d->networkType=S("WIFI");
        d->deviceTotalMemoryMB=8192;d->largeMemoryClass=512;d->memoryClass=256;
    }
    p->deviceParams=d;p->platformParams=platform(content);
    if(cordial_identity_diagnostic.enabled){p->platformParams->viewportWidthMm=static_cast<jint>(width*25.4/96.0);p->platformParams->viewportHeightMm=static_cast<jint>(height*25.4/96.0);}
    return JNITypes<std::shared_ptr<InitParams>>::ToJNIType(env,p);
}
jobject make_start_params(ENV* env,const char* content,jobject surface){
    auto p=std::make_shared<StartAppParams>();p->platformParams=platform(content);
    p->surface=std::dynamic_pointer_cast<Surface>(JNITypes<std::shared_ptr<Object>>::JNICast(env,surface));
    if(!p->surface||!p->surface->isValid())throw std::runtime_error("AppBridge requires live owned Surface");
    p->appStarterPlace=S("");p->appStarterScript=S("");p->selectedTheme=S("Dark");auto identity=session_identity();p->username=S(identity.username.c_str());p->appUserId=identity.id;p->isUnder13=identity.under13;p->membershipType=identity.membership;
    return JNITypes<std::shared_ptr<StartAppParams>>::ToJNIType(env,p);
}
jobject make_platform_params(ENV* env,const char* content,int width,int height){
    auto p=platform(content);
    if(cordial_identity_diagnostic.enabled && width>0 && height>0){
        p->viewportWidthMm=static_cast<jint>(width*25.4/96.0);
        p->viewportHeightMm=static_cast<jint>(height*25.4/96.0);
    }
    return JNITypes<std::shared_ptr<PlatformParams>>::ToJNIType(env,p);
}
jobject make_android_activity(ENV* env){
    return JNITypes<std::shared_ptr<AndroidActivity>>::ToJNIType(env,std::make_shared<AndroidActivity>());
}
}
