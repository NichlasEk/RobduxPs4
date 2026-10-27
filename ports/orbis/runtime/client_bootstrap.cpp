#include "client_bootstrap.h"
#include <map>
#include <sstream>
#include <stdexcept>
using namespace jnivm;
namespace {
class NativeGLExports:public Object {};
class FlagExports:public Object {};
class FlagMap:public Object {
public:
    std::map<std::string,jboolean> values;
    jint size(){return static_cast<jint>(values.size());}
    jboolean isEmpty(){return values.empty();}
};
class FlagsResult:public Object {
public:
    jint provider=0;std::shared_ptr<FlagMap> flags=std::make_shared<FlagMap>();
    static std::shared_ptr<FlagsResult> ctor(ENV*,Class*,jint id){auto p=std::make_shared<FlagsResult>();p->provider=id;return p;}
    void addBoolean(std::shared_ptr<String> name,jboolean value,jboolean){if(!name)throw std::invalid_argument("null flag name");flags->values[*name]=value;}
    jint getNativeFlagProviderId(){return provider;}
    std::shared_ptr<FlagMap> getBooleanCachedMap(){return flags;}
    jboolean resolveFlagValue(std::shared_ptr<String> name){if(!name)return false;auto it=flags->values.find(*name);return it!=flags->values.end()&&it->second;}
};
void register_classes(ENV* env){
    if(env->GetVM()->classes.count("com/roblox/client/flags/NativeFlagsInitResult"))throw std::runtime_error("bootstrap already registered");
    // These peers are backed by the exported JNI functions called below, not
    // synthesized Java success methods. Unknown APIs remain unavailable.
    env->GetClass<NativeGLExports>("com/roblox/engine/jni/NativeGLInterface");
    env->GetClass<FlagExports>("com/roblox/client/flags/FlagJniInterface");
    auto map=env->GetClass<FlagMap>("java/util/Map");map->Hook(env,"size",&FlagMap::size);map->Hook(env,"isEmpty",&FlagMap::isEmpty);
    auto c=env->GetClass<FlagsResult>("com/roblox/client/flags/NativeFlagsInitResult");
    c->Hook(env,"<init>",&FlagsResult::ctor);c->Hook(env,"addBoolean",&FlagsResult::addBoolean);
    c->Hook(env,"getNativeFlagProviderId",&FlagsResult::getNativeFlagProviderId);c->Hook(env,"getBooleanCachedMap",&FlagsResult::getBooleanCachedMap);c->Hook(env,"resolveFlagValue",&FlagsResult::resolveFlagValue);
}
}
namespace cordial {
ClientBootstrap::ClientBootstrap(VM* vm,void* settings_fn,void* flags_fn,std::string settings,std::string names,FILE* report)
    :vm_(vm),settings_fn_(settings_fn),flags_fn_(flags_fn),settings_(std::move(settings)),report_(report){
    if(!vm||!settings_fn||!flags_fn||settings_.empty()||settings_.size()>8*1024*1024)throw std::invalid_argument("bootstrap inputs missing or too large");
    std::istringstream lines(names);std::string line;
    while(std::getline(lines,line)){while(!line.empty()&&(line.back()=='\r'||line.back()==' '))line.pop_back();if(!line.empty())names_.push_back(line);}
    if(names_.empty()||names_.size()>4096)throw std::invalid_argument("bootstrap flag-name list missing or too large");
    register_classes(vm->GetEnv().get());
}
BootstrapStatus ClientBootstrap::status(){std::lock_guard<std::mutex> lock(mutex_);return status_;}
bool ClientBootstrap::run(){
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if(state_==1&&owner_==std::this_thread::get_id())return false;
        ready_.wait(lock,[this]{return state_!=1;});
        if(state_)return state_==2;
        state_=1;owner_=std::this_thread::get_id();
    }
    BootstrapStatus result;JNIEnv* e=nullptr;bool frame=false,attached=false;auto* jvm=vm_->GetJavaVM();
    try{
        // This libjnivm GetEnv auto-attaches rather than returning EDETACHED.
        // Inspect its owned environment under the VM lock so we can detach
        // only a thread this boundary attached, preserving caller exceptions.
        {std::lock_guard<std::mutex> lock(vm_->mtx);
            const auto& context=vm_->GetEnv();if(context)e=context->GetJNIEnv();
        }
        if(!e){if(jvm->AttachCurrentThread(&e,nullptr)!=JNI_OK||!e)throw std::runtime_error("bootstrap thread could not attach to VM");attached=true;}
        if(e->ExceptionCheck()||e->PushLocalFrame(static_cast<jint>(names_.size()+32))<0)throw std::runtime_error("bootstrap JNI frame unavailable");frame=true;
        auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        auto doc=e->NewStringUTF(settings_.c_str()),empty=e->NewStringUTF("");
        if(!cls||!doc||!empty)throw std::runtime_error("bootstrap JNI input allocation failed");
        if(report_)std::fprintf(report_,"BEGIN client settings delivery bytes=%zu\n",settings_.size());
        using Settings=jint(*)(JNIEnv*,jclass,jstring,jstring,jstring);
        result.settings_code=reinterpret_cast<Settings>(settings_fn_)(e,cls,doc,empty,empty);
        if(report_)std::fprintf(report_,"END client settings delivery code=%d pending_exception=%d\n",result.settings_code,e->ExceptionCheck());
        if(result.settings_code!=0||e->ExceptionCheck())throw std::runtime_error("client rejected settings");
        auto strings=e->FindClass("java/lang/String");auto names=e->NewObjectArray(static_cast<jsize>(names_.size()),strings,nullptr);
        if(!names)throw std::runtime_error("flag-name allocation failed");
        for(size_t i=0;i<names_.size();++i){auto name=e->NewStringUTF(names_[i].c_str());e->SetObjectArrayElement(names,static_cast<jsize>(i),name);e->DeleteLocalRef(name);}
        cls=e->FindClass("com/roblox/client/flags/FlagJniInterface");
        if(report_)std::fprintf(report_,"BEGIN native flag registration names=%zu\n",names_.size());
        using Flags=jobject(*)(JNIEnv*,jclass,jobjectArray);
        auto raw=reinterpret_cast<Flags>(flags_fn_)(e,cls,names);
        if(e->ExceptionCheck()||!raw)throw std::runtime_error("native flags returned no result or an exception");
        auto flags=JNITypes<std::shared_ptr<FlagsResult>>::JNICast(vm_->GetEnv().get(),raw);
        if(!flags)throw std::runtime_error("native flags returned the wrong result type");
        result.provider_id=flags->provider;result.cached_flags=flags->flags->values.size();result.complete=true;
        if(report_)std::fprintf(report_,"END native flag registration provider=%d cached=%zu\n",result.provider_id,result.cached_flags);
    }catch(const std::exception& error){if(report_)std::fprintf(report_,"FAIL client bootstrap: %s\n",error.what());}
    catch(...){if(report_)std::fprintf(report_,"FAIL client bootstrap: unknown exception\n");}
    if(frame)e->PopLocalFrame(nullptr);
    if(attached)jvm->DetachCurrentThread();
    {std::lock_guard<std::mutex> lock(mutex_);status_=result;state_=result.complete?2:3;}
    ready_.notify_all();return result.complete;
}
}
