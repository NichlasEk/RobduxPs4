#pragma once
#include <jnivm.h>
#include <functional>
#include <atomic>
#include <array>
namespace cordial {
struct GamepadExports;
struct GamepadEvent;
struct EditorSnapshot {
    jint fields[3]={};unsigned generation=0;
    std::string text;
    jint selectionStart=0,selectionEnd=0,composingStart=-1,composingEnd=-1;
    bool keyboard_requested=false;jint keyboard_flags=0;unsigned restart_requests=0;
};
struct TextBoxSnapshot {jlong handle=0;unsigned generation=0;bool requested=false,password=true,multiline=false,manual_release=false;std::string text;};
struct TextBoxState {std::mutex mutex;TextBoxSnapshot value;};
struct HelperSnapshot {
    unsigned flags_loaded=0,flags_failed=0;
    jlong flag_bytes=0;
    std::string app_ready;
    unsigned experience_started=0,game_loaded=0,orientation_changes=0;
    bool experience_active=false;
    jlong place_id=0;
    jint orientation=0;
    bool orientation_locked=false;
};
struct HelperState {std::mutex mutex;HelperSnapshot value;};
struct EditorState {std::mutex mutex;EditorSnapshot value;};
// Single controlling thread; VM and platform window outlive this boundary.
// This is not a full Android Activity implementation. Unknown APIs stay absent.
class ActivityBoundary {
public:
    ActivityBoundary(jnivm::ENV*,void* window,std::function<bool()> bootstrap,const char* language="en",const char* country="US",const char* android_api_diagnostic="");
    ~ActivityBoundary();
    ActivityBoundary(const ActivityBoundary&)=delete;
    ActivityBoundary& operator=(const ActivityBoundary&)=delete;
    bool initialize(void* fn,const char* internal,const char* obb,const char* external);
    bool start();
    bool stop(); // Explicit lifecycle teardown; never called implicitly by destructor.
    bool attach_input();
    bool pointer_input(const std::array<void*,3>& exports,float x,float y,float dx,float dy,bool move,int click,int back,int right=-1);
    bool wheel_input(void* callback,float x,float y,float steps);
    bool key_input(void* callback,bool down,int evdev_code);
    bool gamepad_input(const GamepadExports&,const GamepadEvent&);
    TextBoxSnapshot textbox_snapshot()const;
    bool finish_text(void* sync,void* finish,jlong handle,const std::u16string& text,void* return_pressed=nullptr);
    bool initialize_assets(void* fn);
    bool configure_storage(const std::array<void*,5>& exports,const char* files,const char* cache,const char* external);
    bool set_app_params(void* fn,const char* content);
    bool prepare_app(const std::array<void*,6>& exports,const std::function<bool()>& restore_session = {});
    bool start_app(void* fn);
    bool update_surfaces(void* update_app,void* update_game);
    void set_trace(std::function<void(const char*,bool)> trace){trace_=std::move(trace);}
    HelperSnapshot helper_snapshot()const;
    jobject input_connection()const{return input_;} // borrowed JNI reference; owner lifetime
    jlong handle()const{return handle_;}
    EditorSnapshot editor_snapshot()const;
    bool finish_requested()const{return finish_->load();}
    const char* error()const{return error_;}
private:
    jnivm::ENV* env_;
    std::function<void(const char*,bool)> trace_;
    std::string content_,android_api_diagnostic_;
    bool params_called_=false,params_ready_=false,app_called_=false,prepare_called_=false,app_ready_=false;
    bool input_attached_=false,assets_initialized_=false,storage_called_=false;
    std::shared_ptr<TextBoxState> textbox_=std::make_shared<TextBoxState>();
    std::shared_ptr<HelperState> helper_=std::make_shared<HelperState>();
    std::shared_ptr<EditorState> editor_=std::make_shared<EditorState>();
    std::shared_ptr<std::atomic<bool>> finish_=std::make_shared<std::atomic<bool>>(false);
    jobject storage_=nullptr,activity_=nullptr,assets_=nullptr,config_=nullptr,surface_=nullptr,input_=nullptr;
    jlong handle_=0;
    int width_=0,height_=0;
    enum class State {fresh,initialized,started,stopped,failed} state_=State::fresh;
    const char* error_="";
};
jobject make_text_state(jnivm::ENV*,const EditorSnapshot&);
int test_activity_boundary();
}
