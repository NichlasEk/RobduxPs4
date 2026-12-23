#include "app_start_trace.h"
#include "cordial_identity_diagnostic.h"
#include "framework.h"
#include "monotonic_clock.h"
#include "native_textbox.h"
#include "shared_prefs.h"
#include "web_bridge.h"
#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <netinet/in.h>
#include <stdexcept>
#include <codecvt>
#include <locale>
#include <cstring>
#include <sys/socket.h>
#include <unistd.h>
using namespace jnivm;
namespace {
std::shared_ptr<String> text(const char* s){return std::make_shared<String>(std::string(s));}
std::shared_ptr<String> stack_trace(ENV*,Class*,std::shared_ptr<Throwable> error){
    if(!error)return text("");
    std::string message="java.lang.Throwable";
    if(error->except){
        try { std::rethrow_exception(error->except); }
        catch(const std::exception& exception){message=exception.what();}
        catch(...){message="Unknown native exception";}
    }
    if(FILE* report=cordial::app_start_log.load(std::memory_order_acquire))
        cordial::diagnostic_report(report,"JNI_THROWABLE %.3000s\n",message.c_str());
    // This VM retains the exception message, but has no Java stack frames.
    return std::make_shared<String>(message);
}
class ClassNotFound : public Throwable {};
class NullName : public Throwable {};
void missing(ENV* env,const char* type,const char* reason){
    auto error=std::make_shared<Throwable>();
    error->clazz=env->GetVM()->classes.at(type);
    error->except=std::make_exception_ptr(std::runtime_error(reason));env->current_exception=error;
}
// Adapted from native/game_activity.cpp; lookup must not call GetClass, which
// implicitly declares absent classes even in a ReturnNull VM.
class ClassLoader : public Object {
public:
    static std::shared_ptr<Class> load(ENV* env,Object*,std::shared_ptr<String> name){
        if(!name){missing(env,"java/lang/NullPointerException","null class name");return nullptr;}
        std::string path=*name;std::replace(path.begin(),path.end(),'.','/');
        auto* vm=env->GetVM();std::lock_guard<std::mutex> lock(vm->mtx);
        auto found=vm->classes.find(path);
        if(found!=vm->classes.end())return found->second;
        missing(env,"java/lang/ClassNotFoundException",path.c_str());return nullptr;
    }
};
// Same field/method descriptors as native/android_classes.cpp. Unknown platform
// version/SoC/client version remain empty, as in the native property provider.
class DeviceStaticParams : public Object {
public:
    std::shared_ptr<String> osVersion,deviceName,appVersion,manufacturer,deviceSku,appBuildVariant,socModel;
    jboolean cpu64Bit=true;
    static std::shared_ptr<DeviceStaticParams> create(const cordial::FrameworkIdentity& identity){
        auto p=std::make_shared<DeviceStaticParams>();
        p->osVersion=text(identity.android_api_diagnostic.c_str());p->deviceName=text(identity.model.c_str());
        p->manufacturer=text(identity.manufacturer.c_str());p->deviceSku=text(identity.device.c_str());
        p->socModel=text("");p->appVersion=text("");p->appBuildVariant=text("development");
        if(cordial::cordial_identity_diagnostic.enabled){
            p->osVersion=text("33");p->deviceName=text("Cordial");p->manufacturer=text("Cordial");
            p->deviceSku=text("cordial");p->socModel=text("cordial");
            p->appVersion=text(cordial::cordial_identity_diagnostic.app_version.c_str());
            p->appBuildVariant=text("release");
        }
        return p;
    }
};
class LoggingProtocol : public Object {
public:
    static jlong getProcessTimestamp(ENV*,Class*){
        static const auto start=cordial::MonotonicClock::now();
        return std::chrono::duration_cast<std::chrono::milliseconds>(cordial::MonotonicClock::now()-start).count();
    }
};
class NativeLocale : public Object {
public:
    static std::shared_ptr<String> getLocale(ENV*,Class*){return text("en_us");}
};
class SessionReporter : public Object {
public:
    static std::shared_ptr<String> getFilesDir(ENV*,Class*){
        return std::make_shared<String>(cordial::shared_prefs::get_files_root());
    }
    static std::shared_ptr<String> getAppVersion(ENV*,Class*){
        return text(cordial::cordial_identity_diagnostic.enabled?cordial::cordial_identity_diagnostic.app_version.c_str():"");
    }
    static std::shared_ptr<String> getEmpty(ENV*,Class*){return text("");}
    static void sendSessionReport(ENV*,Class*,std::shared_ptr<String>,std::shared_ptr<String>){}
    static void setEventTracking(ENV*,Class*,std::shared_ptr<String>,std::shared_ptr<String>,std::shared_ptr<String>,jlong){}
};
class VideoCodecCapability : public Object {};
class MediaCodecInfoUtils : public Object {
public:
    static std::shared_ptr<Array<VideoCodecCapability>> getVideoCodecs(ENV*,Class*){
        return std::make_shared<Array<VideoCodecCapability>>(0);
    }
    static jboolean hevcHardwareEncodingSupported(ENV*,Class*,jint,jint,jint){return JNI_FALSE;}
};
class NetworkUtils : public Object {
public:
    static std::shared_ptr<String> getPublicIPv4Addresseses(ENV*,Class*){
        // Route-only UDP getsockname transmits zero packets and needs no extra PS4 PRX.
        int s=::socket(AF_INET,SOCK_DGRAM,0);
        if(s<0)return text("");
        sockaddr_in dst{};
        dst.sin_family=AF_INET;
        dst.sin_port=htons(80);
        dst.sin_addr.s_addr=htonl(0xc0000201u); // 192.0.2.1 (RFC 5737 TEST-NET-1)
        std::string out;
        sockaddr_in local{};
        socklen_t len=sizeof(local);
        if(::connect(s,reinterpret_cast<sockaddr*>(&dst),sizeof(dst))==0 &&
           ::getsockname(s,reinterpret_cast<sockaddr*>(&local),&len)==0 &&
           local.sin_family==AF_INET){
            uint32_t host_ip=ntohl(local.sin_addr.s_addr);
            if(host_ip!=0 && (host_ip>>24)!=127){
                char buf[INET_ADDRSTRLEN]={};
                if(::inet_ntop(AF_INET,&local.sin_addr,buf,sizeof(buf)))out=buf;
            }
        }
        ::close(s);
        return std::make_shared<String>(out);
    }
};
class MemStorageConnection : public Object {};
// Adapted from native/quote_interface.cpp (Cordial #249): reply [1, 0, text]
// so the engine receives an honest "no AndroidKeyStore" response instead of null.
class NativeQuoteInterface : public Object {
public:
    static std::shared_ptr<Array<jbyte>> requestResponse(
        ENV*, Class*, std::shared_ptr<Array<jbyte>>) {
        static constexpr char kUnavailableMessage[] =
            "java.security.KeyStoreException: AndroidKeyStore is not available";
        constexpr size_t kMessageLen = sizeof(kUnavailableMessage) - 1;
        auto out = std::make_shared<Array<jbyte>>(static_cast<jsize>(2 + kMessageLen));
        jbyte* bytes = out->getArray();
        bytes[0] = 1; // status ok
        bytes[1] = 0; // attestation unavailable
        std::memcpy(bytes + 2, kUnavailableMessage, kMessageLen);
        return out;
    }
};
class AndroidDebug : public Object {
public:
    static jboolean isDebuggerConnected(ENV*, Class*) { return JNI_FALSE; }
};
class AndroidBuild : public Object {
public:
    static std::shared_ptr<String> cordialValue(ENV*, Class*) { return text("Cordial"); }
};
class SystemThemeProtocol : public Object {
public:
    static jboolean isSystemThemeAvailable(ENV*, Class*) { return JNI_TRUE; }
    static jint getSystemTheme(ENV*, Class*) { return 4; } // systemDark
};
class AndroidContext : public Object {};
class AndroidApplication : public Object {
public:
    std::shared_ptr<String> getProcessName(ENV*){return text("com.roblox.client");}
};
class AndroidActivityThread : public Object {
public:
    std::shared_ptr<AndroidApplication> app;
    std::shared_ptr<AndroidApplication> getApplication(ENV*){return app;}
};
// libjnivm stores JNI modified UTF-8. Decode through UTF-16 before returning
// standard UTF-8 bytes: embedded NUL and surrogate pairs must not leak CESU-8.
class StringBridge {
public:
    static std::shared_ptr<Array<jbyte>> getBytes(ENV* env,Object* self,std::shared_ptr<String> charset){
        if(!charset){missing(env,"java/lang/NullPointerException","null charset");return nullptr;}
        if(*charset!="UTF-8"&&*charset!="UTF8"&&*charset!="utf-8"&&*charset!="utf8"){
            missing(env,"java/io/UnsupportedEncodingException","unsupported charset");return nullptr;
        }
        auto str=dynamic_cast<String*>(self);if(!str)throw std::invalid_argument("invalid string receiver");
        auto* e=env->GetJNIEnv();auto local=e->NewStringUTF(str->c_str());
        auto chars=e->GetStringChars(local,nullptr);auto length=e->GetStringLength(local);
        std::u16string units(reinterpret_cast<const char16_t*>(chars),length);
        e->ReleaseStringChars(local,chars);e->DeleteLocalRef(local);
        auto bytes=std::wstring_convert<std::codecvt_utf8_utf16<char16_t>,char16_t>{}.to_bytes(units);
        auto result=std::make_shared<Array<jbyte>>(bytes.size());
        if(!bytes.empty())std::memcpy(result->getArray(),bytes.data(),bytes.size());
        return result;
    }
};
class NativeGL : public Object {
public:
    static void gameLoadedCallback(ENV*,Class*,jlong){}
    static void exitGameWithError(ENV*,Class*,jint){}
    static void noopVoid(ENV*,Class*){}
    static void noopString(ENV*,Class*,std::shared_ptr<String>){}
    static void noopInt(ENV*,Class*,jint){}
    static void noopTwoStrings(ENV*,Class*,std::shared_ptr<String>,std::shared_ptr<String>){}
    static void showKeyboard(ENV*,Class*,jlong,jboolean,std::shared_ptr<Array<jbyte>>,std::shared_ptr<cordial::NativeTextBoxInfo>){}
};
}
namespace cordial {
void register_bootstrap_framework(ENV* env,const FrameworkIdentity& identity){
    if(!identity.android_api_diagnostic.empty() && identity.android_api_diagnostic!="26" && identity.android_api_diagnostic!="33")throw std::runtime_error("unsupported diagnostic Android API");
    auto* vm=env->GetVM();
    env->GetClass("android/util/Log")->Hook(env,"getStackTraceString",&stack_trace);
    register_native_textbox(env);
    register_web_classes(env);
    if(vm->classes.count("java/lang/ClassLoader"))throw std::runtime_error("bootstrap framework already registered");
    // Same explicitly selected experiment as device osVersion and system properties.
    // Do not advertise an Android API level in the production Orbis profile.
    if(!identity.android_api_diagnostic.empty()){
        const jint level=identity.android_api_diagnostic=="26"?26:33;
        env->GetClass("android/os/Build$VERSION")->HookGetterFunction(env,"SDK_INT",
            [level](ENV*,Class*) -> jint {return level;});
    }
    env->GetClass<ClassNotFound>("java/lang/ClassNotFoundException");
    env->GetClass<NullName>("java/lang/NullPointerException");
    env->GetClass("java/io/UnsupportedEncodingException");
    env->GetClass("java/lang/String")->HookInstanceFunction(env,"getBytes",&StringBridge::getBytes);
    auto loader_class=env->GetClass<ClassLoader>("java/lang/ClassLoader");
    loader_class->HookInstanceFunction(env,"loadClass",&ClassLoader::load);
    loader_class->HookInstanceFunction(env,"findClass",&ClassLoader::load);
    auto loader=std::make_shared<ClassLoader>();loader->clazz=loader_class;
    auto get_loader=[loader](ENV*,Object*){return loader;};
    env->GetClass("java/lang/Class")->HookInstanceFunction(env,"getClassLoader",std::move(get_loader));

    shared_prefs::register_classes(env);
    auto ctx_cls=env->GetClass<AndroidContext>("android/content/Context");
    ctx_cls->HookInstanceFunction(env,"getSharedPreferences",&shared_prefs::get_for_object);
    auto app_cls=env->GetClass<AndroidApplication>("android/app/Application");
    app_cls->HookInstanceFunction(env,"getProcessName",&AndroidApplication::getProcessName);
    app_cls->HookInstanceFunction(env,"getSharedPreferences",&shared_prefs::get_for_object);
    auto app_instance=std::make_shared<AndroidApplication>();app_instance->clazz=app_cls;
    auto at_cls=env->GetClass<AndroidActivityThread>("android/app/ActivityThread");
    at_cls->HookInstanceFunction(env,"getApplication",&AndroidActivityThread::getApplication);
    at_cls->Hook(env,"currentActivityThread",[app_instance,at_cls](ENV*,Class*){
        auto t=std::make_shared<AndroidActivityThread>();t->clazz=at_cls;t->app=app_instance;return t;
    });

    auto lp=env->GetClass<LoggingProtocol>("com/roblox/universalapp/logging/LoggingProtocol");
    lp->Hook(env,"getProcessTimestamp",&LoggingProtocol::getProcessTimestamp);
    auto nl=env->GetClass<NativeLocale>("com/roblox/engine/jni/locale/NativeLocaleJavaInterface");
    nl->Hook(env,"getLocale",&NativeLocale::getLocale);
    nl->Hook(env,"getRobloxLocale",&NativeLocale::getLocale);
    nl->Hook(env,"getGameLocale",&NativeLocale::getLocale);
    auto sr=env->GetClass<SessionReporter>("com/roblox/engine/jni/reporter/SessionReporterJavaInterface");
    sr->Hook(env,"getFilesDir",&SessionReporter::getFilesDir);
    sr->Hook(env,"getAppVersion",&SessionReporter::getAppVersion);
    sr->Hook(env,"getLastLoggedInUser",&SessionReporter::getEmpty);
    sr->Hook(env,"getLastLoggedInUserId",&SessionReporter::getEmpty);
    sr->Hook(env,"sendSessionReport",&SessionReporter::sendSessionReport);
    sr->Hook(env,"setEventTrackingGoogleAnalytics",&SessionReporter::setEventTracking);
    env->GetClass<VideoCodecCapability>("com/roblox/engine/jni/video/VideoCodecCapability");
    auto mc=env->GetClass<MediaCodecInfoUtils>("com/roblox/engine/jni/video/MediaCodecInfoUtils");
    mc->Hook(env,"getVideoCodecs",&MediaCodecInfoUtils::getVideoCodecs);
    mc->Hook(env,"hevcHardwareEncodingSupported",&MediaCodecInfoUtils::hevcHardwareEncodingSupported);
    auto nu=env->GetClass<NetworkUtils>("com/roblox/engine/jni/util/NetworkUtils");
    nu->Hook(env,"getPublicIPv4Addresseses",&NetworkUtils::getPublicIPv4Addresseses);
    env->GetClass<MemStorageConnection>("com/roblox/engine/jni/memstorage/Connection");
    auto nq=env->GetClass<NativeQuoteInterface>("com/roblox/engine/jni/NativeQuoteInterface");
    nq->Hook(env,"requestResponse",&NativeQuoteInterface::requestResponse);
    auto dbg=env->GetClass<AndroidDebug>("android/os/Debug");
    dbg->Hook(env,"isDebuggerConnected",&AndroidDebug::isDebuggerConnected);
    auto bld=env->GetClass<AndroidBuild>("android/os/Build");
    const std::string b_mfg=cordial::cordial_identity_diagnostic.enabled?"Cordial":identity.manufacturer;
    const std::string b_mod=cordial::cordial_identity_diagnostic.enabled?"Cordial":identity.model;
    const std::string b_dev=cordial::cordial_identity_diagnostic.enabled?"cordial":identity.device;
    bld->HookGetterFunction(env,"BRAND",[b_mfg](ENV*,Class*){return std::make_shared<String>(b_mfg);});
    bld->HookGetterFunction(env,"MANUFACTURER",[b_mfg](ENV*,Class*){return std::make_shared<String>(b_mfg);});
    bld->HookGetterFunction(env,"MODEL",[b_mod](ENV*,Class*){return std::make_shared<String>(b_mod);});
    bld->HookGetterFunction(env,"DEVICE",[b_dev](ENV*,Class*){return std::make_shared<String>(b_dev);});
    bld->HookGetterFunction(env,"PRODUCT",[b_dev](ENV*,Class*){return std::make_shared<String>(b_dev);});
    for(const char* f:{"BOARD","BOOTLOADER","FINGERPRINT","HARDWARE","TAGS","USER"})
        bld->HookGetterFunction(env,f,&AndroidBuild::cordialValue);
    auto st=env->GetClass<SystemThemeProtocol>("com/roblox/universalapp/systemtheme/SystemThemeProtocol");
    st->Hook(env,"isSystemThemeAvailable",&SystemThemeProtocol::isSystemThemeAvailable);
    st->Hook(env,"getSystemTheme",&SystemThemeProtocol::getSystemTheme);

    auto params=env->GetClass<DeviceStaticParams>("com/roblox/engine/jni/model/DeviceStaticParams");
#define FIELD(name) params->HookInstance(env,#name,&DeviceStaticParams::name)
    FIELD(osVersion);FIELD(deviceName);FIELD(appVersion);FIELD(manufacturer);FIELD(deviceSku);FIELD(appBuildVariant);FIELD(socModel);FIELD(cpu64Bit);
#undef FIELD
    auto gl=env->GetClass<NativeGL>("com/roblox/engine/jni/NativeGLJavaInterface");
    auto device=[identity](ENV*,Class*){return DeviceStaticParams::create(identity);};
    gl->Hook(env,"getDeviceStaticParams",std::move(device));
    gl->Hook(env,"gameLoadedCallback",&NativeGL::gameLoadedCallback);
    gl->Hook(env,"exitGameWithError",&NativeGL::exitGameWithError);
    gl->Hook(env,"gameDidLeave",&NativeGL::noopVoid);
    gl->Hook(env,"onAppShellReloadNeeded",&NativeGL::noopVoid);
    gl->Hook(env,"hideKeyboard",&NativeGL::noopVoid);
    gl->Hook(env,"showKeyboard",&NativeGL::showKeyboard);
    gl->Hook(env,"onLuaTextBoxChangedCallback",&NativeGL::noopString);
    gl->Hook(env,"onLuaTextBoxPropertyChangedCallback",&NativeGL::noopVoid);
    gl->Hook(env,"listenToMotionEvents",&NativeGL::noopString);
    gl->Hook(env,"screenOrientationChanged",&NativeGL::noopInt);
    gl->Hook(env,"openNativeOverlay",&NativeGL::noopTwoStrings);
    gl->Hook(env,"onAppBridgeNotification",&NativeGL::noopTwoStrings);
    gl->Hook(env,"getWebViewUserAgent",&NativeGL::noopVoid);
}
}
