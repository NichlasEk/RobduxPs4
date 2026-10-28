#include "framework.h"
#include <cstring>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
int test_bootstrap_framework(){
    jnivm::VM vm(false,true);register_bootstrap_framework(vm.GetEnv().get(),{"Fixture PS4","Fixture","fixture"});
    auto* e=vm.GetJNIEnv();const auto count=vm.classes.size();
    jclass gl=e->FindClass("com/roblox/engine/jni/NativeGLJavaInterface"),klass=e->FindClass("java/lang/Class"),lc=e->FindClass("java/lang/ClassLoader");CHECK(gl&&klass&&lc);
    jmethodID get=e->GetMethodID(klass,"getClassLoader","()Ljava/lang/ClassLoader;");CHECK(get);
    jobject loader=e->CallObjectMethod(gl,get),again=e->CallObjectMethod(klass,get);CHECK(loader&&e->IsSameObject(loader,again));
    jmethodID load=e->GetMethodID(lc,"loadClass","(Ljava/lang/String;)Ljava/lang/Class;"),find=e->GetMethodID(lc,"findClass","(Ljava/lang/String;)Ljava/lang/Class;");CHECK(load&&find);
    jstring dotted=e->NewStringUTF("com.roblox.engine.jni.NativeGLJavaInterface"),slashed=e->NewStringUTF("com/roblox/engine/jni/NativeGLJavaInterface");
    CHECK(e->IsSameObject(gl,e->CallObjectMethod(loader,load,dotted))&&e->IsSameObject(gl,e->CallObjectMethod(loader,find,slashed)));
    CHECK(!e->FindClass("not/registered")&&vm.classes.size()==count);
    jstring absent=e->NewStringUTF("not.registered");CHECK(!e->CallObjectMethod(loader,load,absent)&&e->ExceptionCheck());
    auto ex=e->ExceptionOccurred();CHECK(e->IsSameObject(e->GetObjectClass(ex),e->FindClass("java/lang/ClassNotFoundException")));e->ExceptionClear();
    CHECK(vm.classes.size()==count&&!e->CallObjectMethod(loader,load,(jstring)nullptr)&&e->ExceptionCheck());
    ex=e->ExceptionOccurred();CHECK(e->IsSameObject(e->GetObjectClass(ex),e->FindClass("java/lang/NullPointerException")));e->ExceptionClear();
    auto getter=e->GetStaticMethodID(gl,"getDeviceStaticParams","()Lcom/roblox/engine/jni/model/DeviceStaticParams;");CHECK(getter);
    jobject params=e->CallStaticObjectMethod(gl,getter);CHECK(params);jclass pc=e->GetObjectClass(params);
    for(auto field:{"deviceName","manufacturer","deviceSku","osVersion","socModel","appVersion","appBuildVariant"}){
        auto id=e->GetFieldID(pc,field,"Ljava/lang/String;");CHECK(id);auto value=(jstring)e->GetObjectField(params,id);CHECK(value);
        const char* bytes=e->GetStringUTFChars(value,nullptr);CHECK(bytes);
        const char* expected=!std::strcmp(field,"deviceName")?"Fixture PS4":!std::strcmp(field,"manufacturer")?"Fixture":!std::strcmp(field,"deviceSku")?"fixture":!std::strcmp(field,"appBuildVariant")?"development":"";
        const bool equal=!std::strcmp(bytes,expected);e->ReleaseStringUTFChars(value,bytes);CHECK(equal);e->DeleteLocalRef(value);
    }
    auto bit=e->GetFieldID(pc,"cpu64Bit","Z");CHECK(bit&&e->GetBooleanField(params,bit));
    CHECK(!e->GetStaticMethodID(gl,"unsupportedMethod","()V")&&!e->ExceptionCheck());
    bool rejected=false;try{register_bootstrap_framework(vm.GetEnv().get(),{});}catch(const std::exception&){rejected=true;}CHECK(rejected);
    jnivm::VM other(false,true);register_bootstrap_framework(other.GetEnv().get(),{"Other","Other","Other"});
    auto* oe=other.GetJNIEnv();jclass oc=oe->FindClass("java/lang/Class");auto og=oe->GetMethodID(oc,"getClassLoader","()Ljava/lang/ClassLoader;");CHECK(og);
    CHECK(oe->CallObjectMethod(oc,og)!=loader&&!oe->ExceptionCheck());
    for(const char* api:{"26","33"}){
        jnivm::VM diagnostic(false,true);
        register_bootstrap_framework(diagnostic.GetEnv().get(),{"Test","Test","test",api});
        auto* de=diagnostic.GetJNIEnv();auto dg=de->FindClass("com/roblox/engine/jni/NativeGLJavaInterface");
        auto dp=de->CallStaticObjectMethod(dg,de->GetStaticMethodID(dg,"getDeviceStaticParams","()Lcom/roblox/engine/jni/model/DeviceStaticParams;"));CHECK(dp);
        auto value=(jstring)de->GetObjectField(dp,de->GetFieldID(de->GetObjectClass(dp),"osVersion","Ljava/lang/String;"));CHECK(value);
        const char* bytes=de->GetStringUTFChars(value,nullptr);CHECK(bytes);bool equal=!std::strcmp(bytes,api);de->ReleaseStringUTFChars(value,bytes);CHECK(equal);
    }
    jnivm::VM invalid(false,true);auto before=invalid.classes.size();rejected=false;
    try{register_bootstrap_framework(invalid.GetEnv().get(),{"Test","Test","test","8.0"});}catch(const std::exception&){rejected=true;}
    CHECK(rejected&&invalid.classes.size()==before);
    return 0;
}
}
