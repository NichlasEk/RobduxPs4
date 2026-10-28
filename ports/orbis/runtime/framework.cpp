#include "framework.h"
#include "native_textbox.h"
#include <algorithm>
#include <stdexcept>
using namespace jnivm;
namespace {
std::shared_ptr<String> text(const char* s){return std::make_shared<String>(std::string(s));}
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
        p->socModel=text("");p->appVersion=text("");p->appBuildVariant=text("development");return p;
    }
};
class NativeGL : public Object {};
}
namespace cordial {
void register_bootstrap_framework(ENV* env,const FrameworkIdentity& identity){
    if(!identity.android_api_diagnostic.empty() && identity.android_api_diagnostic!="26" && identity.android_api_diagnostic!="33")throw std::runtime_error("unsupported diagnostic Android API");
    auto* vm=env->GetVM();
    register_native_textbox(env);
    if(vm->classes.count("java/lang/ClassLoader"))throw std::runtime_error("bootstrap framework already registered");
    env->GetClass<ClassNotFound>("java/lang/ClassNotFoundException");
    env->GetClass<NullName>("java/lang/NullPointerException");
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
