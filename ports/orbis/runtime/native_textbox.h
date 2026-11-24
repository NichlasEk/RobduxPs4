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
};
inline void register_native_textbox(ENV* env){
    if(!env->GetVM()->classes.count("com/roblox/engine/jni/model/NativeTextBoxInfo"))
        env->GetClass<NativeTextBoxInfo>("com/roblox/engine/jni/model/NativeTextBoxInfo")->Hook(env,"<init>",&NativeTextBoxInfo::init);
}
}
