#include "app_start_trace.h"
#include "cordial_identity_diagnostic.h"
#include "framework.h"
#include "native_textbox.h"
#include "web_bridge.h"
#include <algorithm>
#include <stdexcept>
#include <codecvt>
#include <locale>
#include <cstring>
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
        if(cordial::cordial_identity_diagnostic.enabled){p->osVersion=text("33");p->deviceName=text("Cordial");p->manufacturer=text("Cordial");p->deviceSku=text("cordial");p->socModel=text("cordial");p->appBuildVariant=text("release");}
        return p;
    }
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
class NativeGL : public Object {};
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
    auto params=env->GetClass<DeviceStaticParams>("com/roblox/engine/jni/model/DeviceStaticParams");
#define FIELD(name) params->HookInstance(env,#name,&DeviceStaticParams::name)
    FIELD(osVersion);FIELD(deviceName);FIELD(appVersion);FIELD(manufacturer);FIELD(deviceSku);FIELD(appBuildVariant);FIELD(socModel);FIELD(cpu64Bit);
#undef FIELD
    auto gl=env->GetClass<NativeGL>("com/roblox/engine/jni/NativeGLJavaInterface");
    auto device=[identity](ENV*,Class*){return DeviceStaticParams::create(identity);};
    gl->Hook(env,"getDeviceStaticParams",std::move(device));
}
}
