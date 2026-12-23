#include "framework.h"
#include "shared_prefs.h"
#include <cstring>
#include <filesystem>
#include <unistd.h>
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
namespace cordial {
int test_bootstrap_framework(){
    jnivm::VM vm(false,true);register_bootstrap_framework(vm.GetEnv().get(),{"Fixture PS4","Fixture","fixture"});
    auto* e=vm.GetJNIEnv();const auto count=vm.classes.size();
    auto log=e->FindClass("android/util/Log");
    auto trace=e->GetStaticMethodID(log,"getStackTraceString","(Ljava/lang/Throwable;)Ljava/lang/String;");
    CHECK(trace);
    auto no_error=(jstring)e->CallStaticObjectMethod(log,trace,(jthrowable)nullptr);
    CHECK(no_error&&e->GetStringLength(no_error)==0&&!e->ExceptionCheck());

    jclass gl=e->FindClass("com/roblox/engine/jni/NativeGLJavaInterface"),klass=e->FindClass("java/lang/Class"),lc=e->FindClass("java/lang/ClassLoader");CHECK(gl&&klass&&lc);
    auto string_class=e->FindClass("java/lang/String");
    auto getbytes=e->GetMethodID(string_class,"getBytes","(Ljava/lang/String;)[B");CHECK(getbytes);
    const jchar units[]={0x41,0,0xe5,0xd83d,0xde80};
    const unsigned char expected_bytes[]={0x41,0,0xc3,0xa5,0xf0,0x9f,0x9a,0x80};
    auto sample=e->NewString(units,5);auto encoding=e->NewStringUTF("UTF-8");
    auto bytes=(jbyteArray)e->CallObjectMethod(sample,getbytes,encoding);CHECK(bytes&&!e->ExceptionCheck()&&e->GetArrayLength(bytes)==8);
    jbyte actual[8]={};e->GetByteArrayRegion(bytes,0,8,actual);CHECK(!std::memcmp(actual,expected_bytes,8));
    auto empty=e->NewStringUTF("");auto zero=(jbyteArray)e->CallObjectMethod(empty,getbytes,encoding);CHECK(zero&&e->GetArrayLength(zero)==0);
    auto bad=e->NewStringUTF("UTF-16");CHECK(!e->CallObjectMethod(sample,getbytes,bad)&&e->ExceptionCheck());e->ExceptionClear();
    CHECK(!e->CallObjectMethod(sample,getbytes,(jstring)nullptr)&&e->ExceptionCheck());e->ExceptionClear();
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
    auto description=(jstring)e->CallStaticObjectMethod(log,trace,ex);
    CHECK(description&&!e->ExceptionCheck());
    const char* message=e->GetStringUTFChars(description,nullptr);
    CHECK(message&&std::strcmp(message,"null class name")==0);
    e->ReleaseStringUTFChars(description,message);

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
    for(const char* api:{"26","33"}){
        jnivm::VM diagnostic(false,true);
        register_bootstrap_framework(diagnostic.GetEnv().get(),{"Fixture","Fixture","fixture",api});
        auto* de=diagnostic.GetJNIEnv();auto vc=de->FindClass("android/os/Build$VERSION");CHECK(vc);
        auto sdk=de->GetStaticFieldID(vc,"SDK_INT","I");CHECK(sdk);
        CHECK(de->GetStaticIntField(vc,sdk)==(api[0]=='2'?26:33)&&!de->ExceptionCheck());
    }
    {
        auto tmp=std::filesystem::temp_directory_path()/("robdux_103_"+std::to_string(::getpid()));
        std::filesystem::create_directories(tmp);
        shared_prefs::set_files_root(tmp.string());
        jclass at_cls=e->FindClass("android/app/ActivityThread");CHECK(at_cls&&!e->ExceptionCheck());
        jobject at=e->CallStaticObjectMethod(at_cls,e->GetStaticMethodID(at_cls,"currentActivityThread","()Landroid/app/ActivityThread;"));CHECK(at&&!e->ExceptionCheck());
        jobject app=e->CallObjectMethod(at,e->GetMethodID(at_cls,"getApplication","()Landroid/app/Application;"));CHECK(app&&!e->ExceptionCheck());
        jstring pname=e->NewStringUTF("GlobalBasicSettings_13.xml");
        jobject sp=e->CallObjectMethod(app,e->GetMethodID(e->GetObjectClass(app),"getSharedPreferences","(Ljava/lang/String;I)Landroid/content/SharedPreferences;"),pname,0);CHECK(sp&&!e->ExceptionCheck());
        jclass sp_cls=e->GetObjectClass(sp);
        jobject ed=e->CallObjectMethod(sp,e->GetMethodID(sp_cls,"edit","()Landroid/content/SharedPreferences$Editor;"));CHECK(ed&&!e->ExceptionCheck());
        jclass ed_cls=e->GetObjectClass(ed);
        jstring k=e->NewStringUTF("channel"),v=e->NewStringUTF("production");
        jobject ed2=e->CallObjectMethod(ed,e->GetMethodID(ed_cls,"putString","(Ljava/lang/String;Ljava/lang/String;)Landroid/content/SharedPreferences$Editor;"),k,v);CHECK(ed2&&!e->ExceptionCheck());
        e->CallVoidMethod(ed2,e->GetMethodID(ed_cls,"apply","()V"));CHECK(!e->ExceptionCheck());
        jstring got=(jstring)e->CallObjectMethod(sp,e->GetMethodID(sp_cls,"getString","(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;"),k,nullptr);CHECK(got&&!e->ExceptionCheck());
        const char* got_c=e->GetStringUTFChars(got,nullptr);CHECK(got_c&&!std::strcmp(got_c,"production"));e->ReleaseStringUTFChars(got,got_c);
        jclass nu=e->FindClass("com/roblox/engine/jni/util/NetworkUtils");CHECK(nu);
        jstring ip=(jstring)e->CallStaticObjectMethod(nu,e->GetStaticMethodID(nu,"getPublicIPv4Addresseses","()Ljava/lang/String;"));CHECK(ip&&!e->ExceptionCheck());
        jclass sr=e->FindClass("com/roblox/engine/jni/reporter/SessionReporterJavaInterface");CHECK(sr);
        jstring fdir=(jstring)e->CallStaticObjectMethod(sr,e->GetStaticMethodID(sr,"getFilesDir","()Ljava/lang/String;"));CHECK(fdir&&!e->ExceptionCheck());
        jclass mc=e->FindClass("com/roblox/engine/jni/video/MediaCodecInfoUtils");CHECK(mc);
        jobject codecs=e->CallStaticObjectMethod(mc,e->GetStaticMethodID(mc,"getVideoCodecs","()[Lcom/roblox/engine/jni/video/VideoCodecCapability;"));
        CHECK(codecs&&e->GetArrayLength((jobjectArray)codecs)==0&&!e->ExceptionCheck());
        jclass nq=e->FindClass("com/roblox/engine/jni/NativeQuoteInterface");CHECK(nq);
        jbyteArray req=e->NewByteArray(4);
        jbyteArray reply=(jbyteArray)e->CallStaticObjectMethod(nq,e->GetStaticMethodID(nq,"requestResponse","([B)[B"),req);
        CHECK(reply&&e->GetArrayLength(reply)>2&&!e->ExceptionCheck());
        jbyte hdr[2]={};e->GetByteArrayRegion(reply,0,2,hdr);CHECK(hdr[0]==1&&hdr[1]==0);
        jclass dbg=e->FindClass("android/os/Debug");CHECK(dbg);
        CHECK(e->CallStaticBooleanMethod(dbg,e->GetStaticMethodID(dbg,"isDebuggerConnected","()Z"))==JNI_FALSE&&!e->ExceptionCheck());
        jclass bld=e->FindClass("android/os/Build");CHECK(bld);
        jstring board=(jstring)e->GetStaticObjectField(bld,e->GetStaticFieldID(bld,"BOARD","Ljava/lang/String;"));
        CHECK(board&&!e->ExceptionCheck());
        const char* board_c=e->GetStringUTFChars(board,nullptr);CHECK(board_c&&!std::strcmp(board_c,"Cordial"));e->ReleaseStringUTFChars(board,board_c);
        jclass st=e->FindClass("com/roblox/universalapp/systemtheme/SystemThemeProtocol");CHECK(st);
        CHECK(e->CallStaticBooleanMethod(st,e->GetStaticMethodID(st,"isSystemThemeAvailable","()Z"))==JNI_TRUE&&!e->ExceptionCheck());
        CHECK(e->CallStaticIntMethod(st,e->GetStaticMethodID(st,"getSystemTheme","()I"))==4&&!e->ExceptionCheck());
        shared_prefs::set_files_root("");
        std::filesystem::remove_all(tmp);
    }
    return 0;
}
}
