#include "app_start_trace.h"
#include "providers.h"
#include "stat_abi.h"
#ifdef CORDIAL_ORBIS
#include "save_cache_mount.h"
#endif
#include <limits>
#include <cstdlib>
#include <unistd.h>
extern "C" int* cordial_guest_errno();
#include "app_params.h"
#include "native_textbox.h"
#include "shared_prefs.h"
#include <sys/stat.h>
#include "activity.h"
#include "native_gamepad.h"
#include "activity_input.h"
#include "surface.h"
#include "window.h"
#include <algorithm>
#include <stdexcept>
using namespace jnivm;
namespace {
struct AppLocalFrame {
    JNIEnv* e;
    explicit AppLocalFrame(JNIEnv* env):e(env){if(e->PushLocalFrame(32)<0)throw std::runtime_error("app JNI local frame unavailable");}
    ~AppLocalFrame(){e->PopLocalFrame(nullptr);}
};

constexpr const char* name="com/google/androidgamesdk/GameActivity";
class Insets:public Object {
public:jint left=0,top=0,right=0,bottom=0;
};
class WindowInsetsCompatType : public Object {
public:
    static jint statusBars(ENV*, Class*)              { return 1 << 0; }
    static jint navigationBars(ENV*, Class*)          { return 1 << 1; }
    static jint captionBar(ENV*, Class*)              { return 1 << 2; }
    static jint ime(ENV*, Class*)                     { return 1 << 3; }
    static jint systemGestures(ENV*, Class*)          { return 1 << 4; }
    static jint mandatorySystemGestures(ENV*, Class*) { return 1 << 5; }
    static jint tappableElement(ENV*, Class*)         { return 1 << 6; }
    static jint displayCutout(ENV*, Class*)           { return 1 << 7; }
    static jint systemBars(ENV*, Class*)              { return (1 << 0) | (1 << 1) | (1 << 2); }

    static void Register(ENV* env) {
        env->GetClass<WindowInsetsCompatType>("androidx/core/view/WindowInsetsCompat$Type");
        auto c = env->GetClass("androidx/core/view/WindowInsetsCompat$Type");
#define M(name) c->Hook(env, #name, &WindowInsetsCompatType::name)
        M(statusBars); M(navigationBars); M(captionBar); M(ime);
        M(systemGestures); M(mandatorySystemGestures); M(tappableElement);
        M(displayCutout); M(systemBars);
#undef M
    }
};


class NativeHelper:public Object {
public:
    std::shared_ptr<cordial::TextBoxState> textbox;
    void showKeyboard(jlong handle,jboolean,std::shared_ptr<Array<jbyte>> current,std::shared_ptr<cordial::NativeTextBoxInfo> info){
        cordial::TextBoxSnapshot next;next.handle=handle;next.requested=true;
        next.password=!info||info->input_type==5||info->input_type==9||info->input_type==10;
        if(info){next.multiline=info->multiline;next.manual_release=info->manual_release;}
        if(current)for(jsize i=0;i<current->getSize()&&(*current)[i];++i)next.text.push_back(char((*current)[i]));
        std::lock_guard<std::mutex> lock(textbox->mutex);next.generation=textbox->value.generation+1;textbox->value=std::move(next);
    }
    void hideKeyboard(){std::lock_guard<std::mutex> lock(textbox->mutex);textbox->value.requested=false;textbox->value.text.clear();++textbox->value.generation;}
    std::shared_ptr<cordial::HelperState> state;
    void onExperienceStart(){
        if(!state)throw std::logic_error("unowned NativeHelper");
        std::lock_guard<std::mutex> lock(state->mutex);
        ++state->value.experience_started;
        state->value.experience_active=true;
    }
    void onExperienceStop(jdouble){
        if(!state)throw std::logic_error("unowned NativeHelper");
        std::lock_guard<std::mutex> lock(state->mutex);
        state->value.experience_active=false;
    }
    void onGameLoaded(jlong place){
        if(!state)throw std::logic_error("unowned NativeHelper");
        std::lock_guard<std::mutex> lock(state->mutex);++state->value.game_loaded;state->value.place_id=place;
    }
    void onOrientation(jint orientation,jboolean locked){
        if(!state)throw std::logic_error("unowned NativeHelper");
        std::lock_guard<std::mutex> lock(state->mutex);++state->value.orientation_changes;state->value.orientation=orientation;state->value.orientation_locked=locked;
    }
    void onFlagsFailed(){if(!state)throw std::logic_error("unowned NativeHelper");std::lock_guard<std::mutex> lock(state->mutex);++state->value.flags_failed;}
    void onFlagsLoaded(std::shared_ptr<ByteBuffer> bytes){
        if(!state||!bytes||bytes->capacity<0)throw std::invalid_argument("invalid flag notification");
        std::lock_guard<std::mutex> lock(state->mutex);++state->value.flags_loaded;state->value.flag_bytes=bytes->capacity;
    }
    void onAppReady(std::shared_ptr<String> stage){
        if(!state||!stage)throw std::invalid_argument("invalid app-ready notification");
        std::lock_guard<std::mutex> lock(state->mutex);state->value.app_ready=*stage;
    }
    void onDidLogInReceived(std::shared_ptr<String>){}
    void onLuaTextBoxChanged(std::shared_ptr<String>){}
    void onLuaTextBoxPropertyChanged(){}
    void onEngineInitialized(){}
    void setAppUpgradeStatus(jint,jint,std::shared_ptr<String>,std::shared_ptr<String>){}
};
class Resources;
class Activity:public Object {
public:
    std::function<bool()> bootstrap;
    std::shared_ptr<NativeHelper> helper;
    std::shared_ptr<NativeHelper> getNativeHelper(){return helper;}
    void syncCookiesFromEngine(){}
    static std::shared_ptr<String> getAppUpgradeKey(ENV*,Class*){return std::make_shared<String>("");}
    std::shared_ptr<Resources> resources;
    std::shared_ptr<Resources> getResources(){return resources;}
    std::shared_ptr<cordial::EditorState> editor;
    void setImeEditorInfoFields(jint a,jint b,jint c){
        if(!editor)throw std::logic_error("unowned Activity editor");
        std::lock_guard<std::mutex> lock(editor->mutex);
        editor->value.fields[0]=a;editor->value.fields[1]=b;editor->value.fields[2]=c;++editor->value.generation;
    }
    std::shared_ptr<std::atomic<bool>> finish_request;
    void finish(){if(finish_request)*finish_request=true;}
    void setWindowFlags(ENV* env,jint flags,jint mask){
        // This surface has no Android status bar. It cannot request host power
        // policy, secure capture, or restore Android window decorations.
        constexpr jint fullscreen=0x400;
        if((mask&~fullscreen)||(mask&fullscreen&&!(flags&fullscreen)))
            env->GetJNIEnv()->ThrowNew(env->GetJNIEnv()->FindClass("java/lang/Throwable"),"unsupported Orbis window flags");
    }
    std::shared_ptr<Insets> getWindowInsets(ENV*,jint){return std::make_shared<Insets>();}
    std::shared_ptr<Insets> getWaterfallInsets(ENV*){return std::make_shared<Insets>();}
    void bootstrapTheApp(ENV* env){
        if(!bootstrap||!bootstrap())env->GetJNIEnv()->ThrowNew(env->GetJNIEnv()->FindClass("java/lang/Throwable"),"Orbis application bootstrap is unavailable");
    }
};
// Asset access uses the installed archive via AAssetManager_fromJava.
class Assets:public Object {};
class AssetSetup:public Object {};
class NativeSettings:public Object {};
class LocalStorage:public Object {
public:
    std::string files;
    jlong getAllocatableBytes(){
#ifdef CORDIAL_ORBIS
        if(!cordial::save_cache::mount.empty())return std::max<int64_t>(0,cordial::save_cache::available());
#endif
        // Use the audited native filesystem adapter; the SDK statvfs wrapper
        // does not populate its output on Orbis. This measures free bytes,
        // not Android cache eviction or a promise to reserve disk space.
        int* cell=cordial_guest_errno();const int saved=*cell;
        cordial::AndroidStatvfs stats{};
        auto query=reinterpret_cast<int(*)(const char*,cordial::AndroidStatvfs*)>(cordial::stat_symbols().at("statvfs"));
        int result=query(files.c_str(),&stats);
#ifdef CORDIAL_ORBIS
        if(result && (*cell==EPERM || *cell==EACCES)){
            const int directory_error=*cell;
            std::string name=files+"/.cordial-space-XXXXXX";
            int fd=::mkstemp(&name[0]);
            if(fd>=0){
                auto query_fd=reinterpret_cast<int(*)(int,cordial::AndroidStatvfs*)>(cordial::stat_symbols().at("fstatvfs"));
                result=query_fd(fd,&stats);
                ::close(fd);
                if(::unlink(name.c_str())<0){
                    if(FILE* report=cordial::app_start_log.load())
                        cordial::diagnostic_report(report,"STORAGE_SPACE cleanup_error=%d\n",errno);
                }
            }
            if(FILE* report=cordial::app_start_log.load())
                cordial::diagnostic_report(report,"STORAGE_SPACE directory_error=%d file_open=%d file_query_error=%d\n",
                    directory_error,fd>=0,fd>=0 && result?*cell:0);
        }
#endif
        const int failure=*cell;
        *cell=saved;
        if(result||!stats.frsize){
            if(FILE* report=cordial::app_start_log.load(std::memory_order_acquire))
                cordial::diagnostic_report(report,"STORAGE_SPACE rc=%d error=%d frsize=%llu available=0 measured=0\n",
                    result,failure,(unsigned long long)stats.frsize);
            // A failed query cannot guarantee space for a future allocation.
            return 0;
        }
        if(static_cast<int64_t>(stats.bavail)<0)return 0;
        const uint64_t limit=std::numeric_limits<jlong>::max();
        const jlong bytes=stats.bavail>limit/stats.frsize?limit:stats.bavail*stats.frsize;
        if(FILE* report=cordial::app_start_log.load())
            cordial::diagnostic_report(report,"STORAGE_SPACE available=%lld measured=1\n",(long long)bytes);
        return bytes;
    }
};
class JavaLocale:public Object {
public:
    std::string language,country;
    std::shared_ptr<String> getLanguage(){return std::make_shared<String>(language);}
    std::shared_ptr<String> getCountry(){return std::make_shared<String>(country);}
    std::shared_ptr<String> getScript(){return std::make_shared<String>("");}
    std::shared_ptr<String> getVariant(){return std::make_shared<String>("");}
    std::shared_ptr<String> toString(){return std::make_shared<String>(language+"_"+country);}
};
class IndexError:public Throwable {};
class LocaleList:public Object {
public:
    std::shared_ptr<JavaLocale> locale;
    jint size(){return 1;}
    jboolean isEmpty(){return false;}
    std::shared_ptr<JavaLocale> get(ENV* env,jint index){
        if(index==0)return locale;
        auto error=std::make_shared<Throwable>();error->clazz=env->GetVM()->classes.at("java/lang/IndexOutOfBoundsException");
        error->except=std::make_exception_ptr(std::out_of_range("locale index"));env->current_exception=error;return nullptr;
    }
};
class Configuration:public Object {
public:
    std::shared_ptr<JavaLocale> locale;
    std::shared_ptr<LocaleList> getLocales(){auto list=std::make_shared<LocaleList>();list->locale=locale;return list;}
    jfloat fontScale=1.0f;
    // Explicit diagnostic display policy: one dp per pixel, no touch/keyboard,
    // no SIM, no claimed Android version or user appearance preference.
    jint densityDpi=160,screenWidthDp=0,screenHeightDp=0,smallestScreenWidthDp=0;
    jint orientation=0,screenLayout=0,uiMode=0,colorMode=0,touchscreen=1;
    jint keyboard=1,keyboardHidden=0,hardKeyboardHidden=0,navigation=1,navigationHidden=0;
    jint mcc=0,mnc=0,fontWeightAdjustment=0;
};
class DisplayMetrics:public Object {
public:
    jint widthPixels=0,heightPixels=0,densityDpi=160;
    jfloat density=1,scaledDensity=1,xdpi=160,ydpi=160;
};
class Resources:public Object {
public:
    std::shared_ptr<Configuration> configuration;
    std::shared_ptr<DisplayMetrics> metrics;
    std::shared_ptr<Assets> assets;
    std::shared_ptr<Configuration> getConfiguration(){return configuration;}
    std::shared_ptr<DisplayMetrics> getDisplayMetrics(){return metrics;}
    std::shared_ptr<Assets> getAssets(){return assets;}
};
class TextState:public Object {
public:
    std::shared_ptr<String> text=std::make_shared<String>("");
    jint selectionStart=0,selectionEnd=0,composingRegionStart=-1,composingRegionEnd=-1;
};
class InputConnection:public Object {
public:
    std::shared_ptr<cordial::EditorState> editor;
    void setState(ENV* env,std::shared_ptr<TextState> state){
        if(!editor)throw std::logic_error("unowned input connection");
        if(!state||!state->text){env->GetJNIEnv()->ThrowNew(env->GetJNIEnv()->FindClass("java/lang/Throwable"),"null text input state");return;}
        std::lock_guard<std::mutex> lock(editor->mutex);auto& value=editor->value;
        value.text=*state->text;value.selectionStart=state->selectionStart;value.selectionEnd=state->selectionEnd;
        value.composingStart=state->composingRegionStart;value.composingEnd=state->composingRegionEnd;++value.generation;
    }
    void setSoftKeyboardActive(jboolean active,jint flags){
        if(!editor)throw std::logic_error("unowned input connection");
        std::lock_guard<std::mutex> lock(editor->mutex);auto& value=editor->value;
        value.keyboard_requested=active;value.keyboard_flags=flags;++value.generation;
    }
    void restartInput(){if(!editor)throw std::logic_error("unowned input connection");std::lock_guard<std::mutex> lock(editor->mutex);++editor->value.restart_requests;++editor->value.generation;}
};
void* native(ENV* env,const char* method,const char* signature){
    auto c=env->GetVM()->classes.at(name);std::lock_guard<std::mutex> lock(c->mtx);
    auto n=c->natives.find(method);if(n==c->natives.end())return nullptr;
    for(const auto& m:c->methods)if(m->name==method&&m->signature==signature&&m->native==n->second)return n->second;
    return nullptr;
}
}
namespace cordial {
jobject make_text_state(ENV* env,const EditorSnapshot& value){
    auto state=std::make_shared<TextState>();state->text=std::make_shared<String>(value.text);
    state->selectionStart=value.selectionStart;state->selectionEnd=value.selectionEnd;
    state->composingRegionStart=value.composingStart;state->composingRegionEnd=value.composingEnd;
    return JNITypes<std::shared_ptr<TextState>>::ToJNIType(env,state);
}
ActivityBoundary::ActivityBoundary(ENV* env,void* window,std::function<bool()> bootstrap,const char* language,const char* country,const char* android_api_diagnostic):env_(env),android_api_diagnostic_(android_api_diagnostic?android_api_diagnostic:""){
    if(!android_api_diagnostic_.empty() && android_api_diagnostic_!="26" && android_api_diagnostic_!="33")throw std::runtime_error("unsupported diagnostic Android API");
    if(!language||!country||std::string(language).size()!=2||std::string(country).size()!=2)throw std::runtime_error("diagnostic locale requires two-letter language/country");
    width_=cordial_window_width(window);height_=cordial_window_height(window);
    if(width_<=0||height_<=0)throw std::runtime_error("Activity requires a live native window");
    if(env->GetVM()->classes.count(name))throw std::runtime_error("Activity already registered");
    shared_prefs::register_classes(env);
    auto c=env->GetClass<Activity>(name);c->Hook(env,"bootstrapTheApp",&Activity::bootstrapTheApp);
    c->Hook(env,"finish",&Activity::finish);
    c->Hook(env,"syncCookiesFromEngine",&Activity::syncCookiesFromEngine);
    c->Hook(env,"getAppUpgradeKey",&Activity::getAppUpgradeKey);
    c->HookInstanceFunction(env,"getSharedPreferences",&shared_prefs::get_for_object);
    register_native_textbox(env);

    c->Hook(env,"setImeEditorInfoFields",&Activity::setImeEditorInfoFields);
    WindowInsetsCompatType::Register(env);
    register_activity_input(env);
    env->GetClass("com/roblox/engine/jni/NativeInputInterface");
    auto insets=env->GetClass<Insets>("androidx/core/graphics/Insets");
    insets->HookInstance(env,"left",&Insets::left);insets->HookInstance(env,"top",&Insets::top);
    insets->HookInstance(env,"right",&Insets::right);insets->HookInstance(env,"bottom",&Insets::bottom);
    c->Hook(env,"setWindowFlags",&Activity::setWindowFlags);
    c->Hook(env,"getWindowInsets",&Activity::getWindowInsets);
    c->Hook(env,"getWaterfallInsets",&Activity::getWaterfallInsets);
    env->GetClass<Assets>("android/content/res/AssetManager");
    env->GetClass<AssetSetup>("com/roblox/client/JNIAAssetManagerSetup");
    auto lc=env->GetClass<JavaLocale>("java/util/Locale");
    lc->Hook(env,"getLanguage",&JavaLocale::getLanguage);lc->Hook(env,"getCountry",&JavaLocale::getCountry);
    lc->Hook(env,"getScript",&JavaLocale::getScript);lc->Hook(env,"getVariant",&JavaLocale::getVariant);lc->Hook(env,"toString",&JavaLocale::toString);
    env->GetClass<IndexError>("java/lang/IndexOutOfBoundsException");
    auto ll=env->GetClass<LocaleList>("android/os/LocaleList");
    ll->Hook(env,"size",&LocaleList::size);ll->Hook(env,"isEmpty",&LocaleList::isEmpty);ll->Hook(env,"get",&LocaleList::get);
    auto config=env->GetClass<Configuration>("android/content/res/Configuration");
    config->HookInstance(env,"locale",&Configuration::locale);config->Hook(env,"getLocales",&Configuration::getLocales);
#define FIELD(f) config->HookInstance(env,#f,&Configuration::f)
    FIELD(fontScale);FIELD(densityDpi);FIELD(screenWidthDp);FIELD(screenHeightDp);FIELD(smallestScreenWidthDp);FIELD(orientation);
    FIELD(screenLayout);FIELD(uiMode);FIELD(colorMode);FIELD(touchscreen);FIELD(keyboard);FIELD(keyboardHidden);FIELD(hardKeyboardHidden);
    FIELD(navigation);FIELD(navigationHidden);FIELD(mcc);FIELD(mnc);FIELD(fontWeightAdjustment);
#undef FIELD
    auto metrics=env->GetClass<DisplayMetrics>("android/util/DisplayMetrics");
#define M(f) metrics->HookInstance(env,#f,&DisplayMetrics::f)
    M(widthPixels);M(heightPixels);M(densityDpi);M(density);M(scaledDensity);M(xdpi);M(ydpi);
#undef M
    auto res=env->GetClass<Resources>("android/content/res/Resources");
    res->Hook(env,"getConfiguration",&Resources::getConfiguration);res->Hook(env,"getDisplayMetrics",&Resources::getDisplayMetrics);res->Hook(env,"getAssets",&Resources::getAssets);
    c->Hook(env,"getResources",&Activity::getResources);
    auto nh=env->GetClass<NativeHelper>("com/roblox/client/startup/NativeHelper");
    nh->Hook(env,"gameActivity_onFlagsFailed",&NativeHelper::onFlagsFailed);nh->Hook(env,"gameActivity_onFlagsLoaded",&NativeHelper::onFlagsLoaded);nh->Hook(env,"gameActivity_onAppReady",&NativeHelper::onAppReady);
    nh->Hook(env,"gameActivity_showKeyboard",&NativeHelper::showKeyboard);
    nh->Hook(env,"gameActivity_hideKeyboard",&NativeHelper::hideKeyboard);
    nh->Hook(env,"gameActivity_onExperienceStart",&NativeHelper::onExperienceStart);
    nh->Hook(env,"gameActivity_onExperienceStop",&NativeHelper::onExperienceStop);
    nh->Hook(env,"gameActivity_onGameLoaded",&NativeHelper::onGameLoaded);
    nh->Hook(env,"gameActivity_onScreenOrientationChanged",&NativeHelper::onOrientation);
    nh->Hook(env,"gameActivity_onDidLogInReceived",&NativeHelper::onDidLogInReceived);
    nh->Hook(env,"gameActivity_onLuaTextBoxChanged",&NativeHelper::onLuaTextBoxChanged);
    nh->Hook(env,"gameActivity_onLuaTextBoxPropertyChanged",&NativeHelper::onLuaTextBoxPropertyChanged);
    nh->Hook(env,"gameActivity_onEngineInitialized",&NativeHelper::onEngineInitialized);
    nh->Hook(env,"gameActivity_setAppUpgradeStatus",&NativeHelper::setAppUpgradeStatus);
    c->Hook(env,"getNativeHelper",&Activity::getNativeHelper);
    auto ts=env->GetClass<TextState>("com/google/androidgamesdk/gametextinput/State");
#define T(f) ts->HookInstance(env,#f,&TextState::f)
    T(text);T(selectionStart);T(selectionEnd);T(composingRegionStart);T(composingRegionEnd);
#undef T
    auto input=env->GetClass<InputConnection>("com/google/androidgamesdk/gametextinput/InputConnection");
    input->Hook(env,"setState",&InputConnection::setState);input->Hook(env,"setSoftKeyboardActive",&InputConnection::setSoftKeyboardActive);input->Hook(env,"restartInput",&InputConnection::restartInput);
    auto a=std::make_shared<Activity>();a->bootstrap=std::move(bootstrap);a->finish_request=finish_;a->editor=editor_;a->helper=std::make_shared<NativeHelper>();a->helper->state=helper_;a->helper->textbox=textbox_;
    auto cfg=std::make_shared<Configuration>();cfg->locale=std::make_shared<JavaLocale>();cfg->locale->language=language;cfg->locale->country=country;cfg->screenWidthDp=width_;cfg->screenHeightDp=height_;
    cfg->smallestScreenWidthDp=std::min(width_,height_);cfg->orientation=width_>=height_?2:1;
    auto res_instance=std::make_shared<Resources>();res_instance->configuration=cfg;res_instance->assets=std::make_shared<Assets>();
    res_instance->metrics=std::make_shared<DisplayMetrics>();res_instance->metrics->widthPixels=width_;res_instance->metrics->heightPixels=height_;a->resources=res_instance;
    auto input_instance=std::make_shared<InputConnection>();input_instance->editor=editor_;
    auto* e=env->GetJNIEnv();
    auto retain=[e](jobject local){auto global=e->NewGlobalRef(local);e->DeleteLocalRef(local);return global;};
    activity_=retain(JNITypes<std::shared_ptr<Activity>>::ToJNIType(env,a));
    assets_=retain(JNITypes<std::shared_ptr<Assets>>::ToJNIType(env,res_instance->assets));
    input_=retain(JNITypes<std::shared_ptr<InputConnection>>::ToJNIType(env,input_instance));
    config_=retain(JNITypes<std::shared_ptr<Configuration>>::ToJNIType(env,cfg));
    surface_=retain(create_surface(e,window));
    if(!activity_||!assets_||!config_||!surface_||!input_){state_=State::failed;error_="Activity JNI allocation failed";}
}
HelperSnapshot ActivityBoundary::helper_snapshot()const{
    std::lock_guard<std::mutex> lock(helper_->mutex);return helper_->value;
}
EditorSnapshot ActivityBoundary::editor_snapshot()const{
    std::lock_guard<std::mutex> lock(editor_->mutex);
    return editor_->value;
}
ActivityBoundary::~ActivityBoundary(){
    auto* e=env_->GetJNIEnv();for(auto ref:{storage_,input_,surface_,config_,assets_,activity_})if(ref)e->DeleteGlobalRef(ref);
}
bool ActivityBoundary::initialize(void* fn,const char* internal,const char* obb,const char* external){
    if(state_!=State::fresh||!fn||!internal||!obb||!external){error_="invalid Activity init state/arguments";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before Activity init";return false;}
    state_=State::failed;
    auto a=e->NewStringUTF(internal),b=e->NewStringUTF(obb),c=e->NewStringUTF(external);
    using Init=jlong(*)(JNIEnv*,jobject,jstring,jstring,jstring,jobject,jbyteArray,jobject);
    try{handle_=reinterpret_cast<Init>(fn)(e,activity_,a,b,c,assets_,nullptr,config_);}
    catch(...){e->DeleteLocalRef(a);e->DeleteLocalRef(b);e->DeleteLocalRef(c);error_="Activity initializer threw";return false;}
    e->DeleteLocalRef(a);e->DeleteLocalRef(b);e->DeleteLocalRef(c);
    if(e->ExceptionCheck()||!handle_||finish_requested()){error_="Activity initializer returned no handle, a pending exception, or requested finish";return false;}
    state_=State::initialized;return true;
}
bool ActivityBoundary::initialize_assets(void* fn){
    if(state_!=State::initialized||assets_initialized_||!fn||finish_requested()){error_="invalid asset initialization state/arguments";return false;}
    auto* e=env_->GetJNIEnv();
    if(e->ExceptionCheck()){error_="pending exception before asset initialization";return false;}
    auto cls=e->FindClass("com/roblox/client/JNIAAssetManagerSetup");
    if(!cls||e->ExceptionCheck()){error_="asset setup class missing";return false;}
    assets_initialized_=true; // A partial native call must never be replayed.
    try{reinterpret_cast<void(*)(JNIEnv*,jclass,jobject)>(fn)(e,cls,assets_);}
    catch(...){e->DeleteLocalRef(cls);state_=State::failed;error_="asset initializer threw";return false;}
    e->DeleteLocalRef(cls);
    if(e->ExceptionCheck()){state_=State::failed;error_="asset initializer exception";return false;}
    return true;
}
bool ActivityBoundary::configure_storage(const std::array<void*,5>& exports,const char* files,const char* cache,const char* external){
    if(state_!=State::initialized||!assets_initialized_||storage_called_||std::any_of(exports.begin(),exports.end(),[](void* p){return !p;})){error_="invalid storage state/exports";return false;}
    for(auto path:{files,cache,external}){struct stat info{};if(!path||path[0]!='/'||stat(path,&info)||!S_ISDIR(info.st_mode)){error_="storage directory unavailable";return false;}}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending storage exception";return false;}storage_called_=true;
    try{
        AppLocalFrame frame(e);env_->GetClass<NativeSettings>("com/roblox/engine/jni/NativeSettingsInterface");auto storage_class=env_->GetClass<LocalStorage>("com/roblox/client/LocalStorageManager");
        storage_class->Hook(env_,"getAllocatableBytes",&LocalStorage::getAllocatableBytes);
        auto storage=std::make_shared<LocalStorage>();storage->files=files;
        shared_prefs::set_files_root(files);
        auto local=JNITypes<std::shared_ptr<LocalStorage>>::ToJNIType(env_,storage);
        storage_=e->NewGlobalRef(local);
        if(!storage_||e->ExceptionCheck()){state_=State::failed;error_="storage receiver allocation failed";return false;}
        auto cls=e->FindClass("com/roblox/engine/jni/NativeSettingsInterface");auto f=e->NewStringUTF(files),c=e->NewStringUTF(cache),x=e->NewStringUTF(external);
        if(!cls||!f||!c||!x||e->ExceptionCheck()){state_=State::failed;error_="storage JNI allocation failed";return false;}
        const char* names[]={"nativeSetFilesDirectory","nativeSetCacheDirectory","nativeSetExternalDirectory","nativeSetBaseDataDirectories","initStorageManagerNativeV3"};
        for(int i=0;i<5;++i){
            if(trace_)trace_(names[i],true);
            if(i<3)reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(exports[i])(e,cls,i==0?f:i==1?c:x);
            else if(i==3)reinterpret_cast<void(*)(JNIEnv*,jclass,jstring,jstring)>(exports[i])(e,cls,f,c);
            else reinterpret_cast<void(*)(JNIEnv*,jobject,jobject,jstring,jstring)>(exports[i])(e,storage_,assets_,f,c);
            if(e->ExceptionCheck()||finish_requested()){state_=State::failed;error_=names[i];return false;}
            if(trace_)trace_(names[i],false);
        }
        return true;
    }catch(...){state_=State::failed;error_="storage callback threw";return false;}
}
// Same exported JNI UI path as native/game_activity.cpp; AGDK touch alone does not hit-test the shell.
TextBoxSnapshot ActivityBoundary::textbox_snapshot()const{
    std::lock_guard<std::mutex> lock(textbox_->mutex);return textbox_->value;
}
bool ActivityBoundary::finish_text(void* sync,void* finish,jlong handle,const std::u16string& text,void* return_pressed){
    if(state_!=State::started||!app_ready_||!sync||!finish||text.size()>2048){error_="invalid text input state";return false;}
    auto current=textbox_snapshot();if(!current.requested||current.handle!=handle){error_="stale text focus";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending text exception";return false;}
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        auto value=e->NewString(reinterpret_cast<const jchar*>(text.data()),text.size());
        if(!cls||!value){error_="text JNI allocation failed";return false;}
        reinterpret_cast<void(*)(JNIEnv*,jclass,jstring,jint)>(sync)(e,cls,value,text.size());
        const bool submit=return_pressed && !current.multiline;
        if(submit && !e->ExceptionCheck())
            reinterpret_cast<void(*)(JNIEnv*,jclass,jlong)>(return_pressed)(e,cls,handle);
        if(!e->ExceptionCheck() && (!submit || !current.manual_release))
            reinterpret_cast<void(*)(JNIEnv*,jclass,jlong,jstring,jboolean,jint)>(finish)(e,cls,handle,value,submit?JNI_TRUE:JNI_FALSE,text.size());
        if(e->ExceptionCheck()){error_="text callback exception";return false;}
        return true;
    }catch(...){error_="text callback threw";return false;}
}
bool ActivityBoundary::wheel_input(void* callback,float x,float y,float steps){
    if(state_!=State::started||!app_ready_||!app_called_||!input_attached_||!callback){
        error_="invalid wheel input state/export";return false;
    }
    auto* e=env_->GetJNIEnv();
    if(e->ExceptionCheck()){error_="pending wheel input exception";return false;}
    try{
        AppLocalFrame frame(e);
        auto cls=e->FindClass("com/roblox/engine/jni/NativeInputInterface");
        if(!cls||e->ExceptionCheck()){error_="missing wheel input class";return false;}
        reinterpret_cast<void(*)(JNIEnv*,jclass,jfloat,jfloat,jfloat)>(callback)(e,cls,x,y,steps);
        if(e->ExceptionCheck()){error_="wheel input callback exception";return false;}
        return true;
    }catch(...){error_="wheel input callback threw";return false;}
}
bool ActivityBoundary::key_input(void* callback,bool down,int evdev_code){
    if(state_!=State::started||!app_ready_||!app_called_||!input_attached_||!callback||evdev_code<1||evdev_code>255){error_="invalid key input state/arguments";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending key input exception";return false;}
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        if(!cls){error_="missing key input class";return false;}
        // This native consumes evdev scan codes, as verified by Linux Cordial;
        // Android AKEYCODE_W (51) would incorrectly deliver KEY_COMMA.
        reinterpret_cast<void(*)(JNIEnv*,jclass,jboolean,jint,jint,jboolean)>(callback)(e,cls,down?JNI_TRUE:JNI_FALSE,evdev_code,0,JNI_FALSE);
        if(e->ExceptionCheck()){error_="key input callback exception";return false;}return true;
    }catch(...){error_="key input callback threw";return false;}
}
bool ActivityBoundary::gamepad_input(const GamepadExports& api,const GamepadEvent& event){
    if(state_!=State::started||!app_ready_||!app_called_||!input_attached_||!api.complete()){
        error_="invalid gamepad input state/exports";return false;
    }
    auto* e=env_->GetJNIEnv();
    if(e->ExceptionCheck()){error_="pending gamepad input exception";return false;}
    try{
        AppLocalFrame frame(e);
        auto cls=e->FindClass("com/roblox/engine/jni/NativeInputInterface");
        if(!cls||e->ExceptionCheck()){error_="missing gamepad input class";return false;}
        constexpr jint id=0,playstation=1;
        // INFERRED by the Linux adapter as SOURCE_GAMEPAD | SOURCE_JOYSTICK.
        constexpr jint source=0x401|0x01000010;
        switch(event.kind){
            case GamepadEvent::Connect:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint,jint)>(api.connect)(e,cls,id,playstation);break;
            case GamepadEvent::Disconnect:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint)>(api.disconnect)(e,cls,id);break;
            case GamepadEvent::SupportedKey:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint,jint,jboolean,jint)>(api.supported_key)(
                    e,cls,id,event.code,JNI_TRUE,playstation);break;
            case GamepadEvent::SupportedMotion:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint,jint,jint,jboolean,jint)>(api.supported_motion)(
                    e,cls,id,event.code,source,JNI_TRUE,playstation);break;
            case GamepadEvent::Button:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint,jint,jint)>(api.button)(e,cls,id,event.code,event.value);break;
            case GamepadEvent::Axis:
                reinterpret_cast<void(*)(JNIEnv*,jclass,jint,jint,jfloat,jfloat,jfloat)>(api.axis)(
                    e,cls,id,event.code,event.x,event.y,event.z);break;
            default:error_="invalid gamepad event";return false;
        }
        if(e->ExceptionCheck()){error_="gamepad input callback exception";return false;}
        return true;
    }catch(...){error_="gamepad input callback threw";return false;}
}
bool ActivityBoundary::pointer_input(const std::array<void*,3>& exports,float x,float y,float dx,float dy,bool move,int click,int back,int right){
    if(state_!=State::started||!app_ready_||!app_called_||!input_attached_||!exports[0]||!exports[1]||!exports[2]||click < -1||click>1||back < -1||back>1||right < -1||right>1){error_="invalid pointer input state/exports";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending input exception";return false;}
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeInputInterface");
        auto gl=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        if(!cls||!gl){error_="missing input class";return false;}
        if(right>=0)reinterpret_cast<void(*)(JNIEnv*,jclass,jfloat,jfloat,jboolean,jint)>(exports[1])(e,cls,x,y,right?JNI_TRUE:JNI_FALSE,1);
        if(!e->ExceptionCheck()&&move)reinterpret_cast<void(*)(JNIEnv*,jclass,jfloat,jfloat,jfloat,jfloat)>(exports[0])(e,cls,x,y,dx,dy);
        if(!e->ExceptionCheck()&&click>=0)reinterpret_cast<void(*)(JNIEnv*,jclass,jfloat,jfloat,jboolean,jint)>(exports[1])(e,cls,x,y,click?JNI_TRUE:JNI_FALSE,0);
        if(!e->ExceptionCheck()&&back>=0)reinterpret_cast<void(*)(JNIEnv*,jclass,jboolean,jint,jint,jboolean)>(exports[2])(e,gl,back?JNI_TRUE:JNI_FALSE,1,0,JNI_FALSE);
        if(e->ExceptionCheck()){error_="input callback exception";return false;}return true;
    }catch(...){error_="input callback threw";return false;}
}
bool ActivityBoundary::set_app_params(void* fn,const char* content){
    if(state_!=State::initialized||!assets_initialized_||params_called_||!fn||!content){error_="invalid InitParams state/arguments";return false;}
    struct stat info{};if(stat(content,&info)||!S_ISDIR(info.st_mode)){error_="content directory unavailable";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before InitParams";return false;}
    params_called_=true;content_=content;
    try{
        AppLocalFrame frame(e);register_app_params(env_);auto params=make_init_params(env_,content,width_,height_,android_api_diagnostic_.c_str());
        reinterpret_cast<void(*)(JNIEnv*,jobject,jobject)>(fn)(e,activity_,params);e->DeleteLocalRef(params);
        if(e->ExceptionCheck()){state_=State::failed;error_="InitParams native exception";return false;}
        params_ready_=true;return true;
    }catch(...){state_=State::failed;error_="InitParams threw";return false;}
}
bool ActivityBoundary::prepare_app(const std::array<void*,6>& exports,const std::function<bool()>& restore_session){
    if(state_!=State::started||!params_ready_||prepare_called_||std::any_of(exports.begin(),exports.end(),[](void* p){return !p;})||finish_requested()){error_="invalid AppBridge preparation state/arguments";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before AppBridge preparation";return false;}
    prepare_called_=true;
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        if(!cls){state_=State::failed;error_="NativeGLInterface missing";return false;}
        auto params=make_init_params(env_,content_.c_str(),width_,height_,android_api_diagnostic_.c_str());
        auto context=e->NewStringUTF("ASMA.start");auto history=make_exit_history(env_);
        if(!params||!context||!history||e->ExceptionCheck()){state_=State::failed;error_="AppBridge parameter allocation failed";return false;}
        const char* names[]={"nativePostClientSettingsLoadedInitialization3","nativeGameGlobalInit","nativeUpdateAdapterInit","nativeAppBridgeV2InitWithParams","nativeAppBridgeStartLuaAppDM","setTaskSchedulerBackgroundMode"};
        for(int i=0;i<6;++i){
            if(trace_)trace_(names[i],true);
            if(i==0||i==3)reinterpret_cast<void(*)(JNIEnv*,jclass,jobject)>(exports[i])(e,cls,i==0?history:params);
            else if(i==5)reinterpret_cast<void(*)(JNIEnv*,jclass,jboolean,jstring)>(exports[i])(e,cls,JNI_FALSE,context);
            else reinterpret_cast<void(*)(JNIEnv*,jclass)>(exports[i])(e,cls);
            if(e->ExceptionCheck()||finish_requested()){state_=State::failed;error_=names[i];return false;}
            if(trace_)trace_(names[i],false);
            // The cookie jar exists after init; restore before Lua chooses its route.
            if(i==3&&restore_session&&!restore_session()){state_=State::failed;error_="session restore before Lua AppDM";return false;}
        }
        app_ready_=true;return true;
    }catch(...){state_=State::failed;error_="AppBridge preparation threw";return false;}
}
bool ActivityBoundary::start_app(void* fn){
    if(state_!=State::started||!app_ready_||app_called_||!fn||finish_requested()){error_="invalid AppBridge start state/arguments";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before AppBridge";return false;}
    app_called_=true;
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        if(!cls){error_="NativeGLInterface missing";state_=State::failed;return false;}
        auto params=make_start_params(env_,content_.c_str(),surface_);
        reinterpret_cast<void(*)(JNIEnv*,jclass,jobject)>(fn)(e,cls,params);
        e->DeleteLocalRef(params);e->DeleteLocalRef(cls);
        if(e->ExceptionCheck()){state_=State::failed;error_="AppBridge native exception";return false;}
        return true;
    }catch(...){state_=State::failed;error_="AppBridge threw";return false;}
}
bool ActivityBoundary::update_surfaces(void* update_app,void* update_game){
    if(state_!=State::started||!app_called_||finish_requested()){error_="invalid AppBridge surface update state";return false;}
    if(!update_app&&!update_game)return true;
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before AppBridge surface update";return false;}
    try{
        AppLocalFrame frame(e);auto cls=e->FindClass("com/roblox/engine/jni/NativeGLInterface");
        if(!cls){error_="NativeGLInterface missing";state_=State::failed;return false;}
        auto params=make_platform_params(env_,content_.c_str(),width_,height_);
        auto act=update_game?make_android_activity(env_):nullptr;
        if(!params||(update_game&&!act)||e->ExceptionCheck()){state_=State::failed;error_="AppBridge surface parameter allocation failed";return false;}
        if(update_app){
            if(trace_)trace_("nativeAppBridgeV2UpdateSurfaceAppWithPlatformParams",true);
            reinterpret_cast<void(*)(JNIEnv*,jclass,jobject,jobject)>(update_app)(e,cls,surface_,params);
            if(e->ExceptionCheck()||finish_requested()){state_=State::failed;error_="nativeAppBridgeV2UpdateSurfaceAppWithPlatformParams";return false;}
            if(trace_)trace_("nativeAppBridgeV2UpdateSurfaceAppWithPlatformParams",false);
        }
        if(update_game){
            if(trace_)trace_("nativeAppBridgeV2UpdateSurfaceGameWithPlatformParams",true);
            reinterpret_cast<void(*)(JNIEnv*,jclass,jobject,jobject,jobject)>(update_game)(e,cls,surface_,params,act);
            if(e->ExceptionCheck()||finish_requested()){state_=State::failed;error_="nativeAppBridgeV2UpdateSurfaceGameWithPlatformParams";return false;}
            if(trace_)trace_("nativeAppBridgeV2UpdateSurfaceGameWithPlatformParams",false);
        }
        return true;
    }catch(...){state_=State::failed;error_="AppBridge surface update threw";return false;}
}
bool ActivityBoundary::attach_input(){
    if(state_!=State::initialized||finish_requested()||input_attached_){error_="invalid input attachment state";return false;}
    auto* e=env_->GetJNIEnv();
    auto fn=native(env_,"setInputConnectionNative","(JLcom/google/androidgamesdk/gametextinput/InputConnection;)V");
    if(!fn||e->ExceptionCheck()){error_="input attachment callback missing or pending exception";return false;}
    // Once invoked, do not replay a potentially partial native attachment.
    input_attached_=true;
    try{reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jobject)>(fn)(e,activity_,handle_,input_);}
    catch(...){state_=State::failed;error_="input attachment threw";return false;}
    if(e->ExceptionCheck()){state_=State::failed;error_="input attachment exception";return false;}
    return true;
}
bool ActivityBoundary::start(){
    if(state_!=State::initialized||finish_requested()){error_="Activity not initialized or already advanced";return false;}
    auto* e=env_->GetJNIEnv();if(e->ExceptionCheck()){error_="pending exception before lifecycle";return false;}
    const char* methods[]={"onStartNative","onResumeNative","onSurfaceCreatedNative","onSurfaceChangedNative","onContentRectChangedNative","onWindowFocusChangedNative"};
    const char* signatures[]={"(J)V","(J)V","(JLandroid/view/Surface;)V","(JLandroid/view/Surface;III)V","(JIIII)V","(JZ)V"};
    void* callbacks[6];
    for(int i=0;i<6;++i){callbacks[i]=native(env_,methods[i],signatures[i]);if(!callbacks[i]){error_=methods[i];return false;}}
    // Preflight every callback before any lifecycle side effect. A callback
    // exception makes the partial transition terminal; never replay it.
    state_=State::failed;
    try{
        for(int i=0;i<6;++i){
            if(trace_)trace_(methods[i],true);
            switch(i){
            case 0:case 1:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong)>(callbacks[i])(e,activity_,handle_);break;
            case 2:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jobject)>(callbacks[i])(e,activity_,handle_,surface_);break;
            case 3:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jobject,jint,jint,jint)>(callbacks[i])(e,activity_,handle_,surface_,1,width_,height_);break;
            case 4:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jint,jint,jint,jint)>(callbacks[i])(e,activity_,handle_,0,0,width_,height_);break;
            case 5:reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jboolean)>(callbacks[i])(e,activity_,handle_,JNI_TRUE);break;
            }
            if(trace_)trace_(methods[i],false);
            if(e->ExceptionCheck()||finish_requested()){error_=methods[i];return false;}
        }
    }catch(...){error_="lifecycle callback threw";return false;}
    state_=State::started;return true;
}
bool ActivityBoundary::stop(){
    if(state_!=State::started){error_="Activity not started or teardown already attempted";return false;}
    auto* e=env_->GetJNIEnv();
    if(e->ExceptionCheck()){error_="pending exception before teardown";return false;}
    // Same explicit order as the Linux runtime's looper::teardown. Resolve all
    // registered natives before side effects; missing callbacks are not success.
    const char* methods[]={"onWindowFocusChangedNative","onPauseNative",
        "onSurfaceDestroyedNative","onStopNative","terminateNativeCode"};
    void* callbacks[5];
    for(int i=0;i<5;++i){
        callbacks[i]=native(env_,methods[i],i==0?"(JZ)V":"(J)V");
        if(!callbacks[i]){error_=methods[i];return false;}
    }
    state_=State::failed; // Do not replay a partially completed teardown.
    try{
        for(int i=0;i<5;++i){
            if(trace_)trace_(methods[i],true);
            if(i==0)reinterpret_cast<void(*)(JNIEnv*,jobject,jlong,jboolean)>(callbacks[i])(e,activity_,handle_,JNI_FALSE);
            else reinterpret_cast<void(*)(JNIEnv*,jobject,jlong)>(callbacks[i])(e,activity_,handle_);
            if(e->ExceptionCheck()){error_=methods[i];return false;}
            if(trace_)trace_(methods[i],false);
        }
    }catch(...){error_="teardown callback threw";return false;}
    handle_=0;state_=State::stopped;return true;
}

}
