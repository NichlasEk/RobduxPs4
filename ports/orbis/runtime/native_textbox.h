#pragma once
#include <jnivm.h>
namespace cordial {
using namespace jnivm;
// Constructor descriptor observed in the client JNI trace; same schema as Linux.
class NativeTextBoxInfo:public Object {
public:
    jint input_type=0;
    bool multiline=false,manual_release=false;
    static std::shared_ptr<NativeTextBoxInfo> init(ENV*,Class*,jfloat,jfloat,jfloat,jfloat,jfloat,
        jboolean multiline,jint,jint,jint,jint,jint input_type,jint,jboolean manual_release,jboolean,jboolean){
        auto value=std::make_shared<NativeTextBoxInfo>();value->input_type=input_type;
        value->multiline=multiline;value->manual_release=manual_release;return value;
    }
    static std::shared_ptr<NativeTextBoxInfo> init_padded(ENV* env,Class* cl,jfloat f0,jfloat f1,jfloat f2,jfloat f3,jfloat f4,
        jboolean multiline,jint a,jint b,jint c,jint d,jint input_type,jint e,jboolean manual_release,jboolean f,jboolean g,
        jfloat,jfloat,jfloat,jfloat){
        return init(env,cl,f0,f1,f2,f3,f4,multiline,a,b,c,d,input_type,e,manual_release,f,g);
    }
    static std::shared_ptr<NativeTextBoxInfo> init_legacy(ENV* env,Class* cl,jfloat f0,jfloat f1,jfloat f2,jfloat f3,jfloat f4,
        jboolean multiline,jint a,jint b,jint c,jint d,jint input_type,jint e,jboolean manual_release,jboolean f){
        return init(env,cl,f0,f1,f2,f3,f4,multiline,a,b,c,d,input_type,e,manual_release,f,JNI_FALSE);
    }
};
inline void register_native_textbox(ENV* env){
    if(!env->GetVM()->classes.count("com/roblox/engine/jni/model/NativeTextBoxInfo")){
        auto c=env->GetClass<NativeTextBoxInfo>("com/roblox/engine/jni/model/NativeTextBoxInfo");
        c->Hook(env,"<init>",&NativeTextBoxInfo::init);
        c->Hook(env,"<init>",&NativeTextBoxInfo::init_padded);
        c->Hook(env,"<init>",&NativeTextBoxInfo::init_legacy);
    }
}
}
