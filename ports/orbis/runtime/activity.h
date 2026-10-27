#pragma once
#include <jnivm.h>
#include <functional>
#include <atomic>
namespace cordial {
// Single controlling thread; VM and platform window outlive this boundary.
// This is not a full Android Activity implementation. Unknown APIs stay absent.
class ActivityBoundary {
public:
    ActivityBoundary(jnivm::ENV*,void* window,std::function<bool()> bootstrap);
    ~ActivityBoundary();
    ActivityBoundary(const ActivityBoundary&)=delete;
    ActivityBoundary& operator=(const ActivityBoundary&)=delete;
    bool initialize(void* fn,const char* internal,const char* obb,const char* external);
    bool start();
    jlong handle()const{return handle_;}
    bool finish_requested()const{return finish_->load();}
    const char* error()const{return error_;}
private:
    jnivm::ENV* env_;
    std::shared_ptr<std::atomic<bool>> finish_=std::make_shared<std::atomic<bool>>(false);
    jobject activity_=nullptr,assets_=nullptr,config_=nullptr,surface_=nullptr;
    jlong handle_=0;
    int width_=0,height_=0;
    enum class State {fresh,initialized,started,failed} state_=State::fresh;
    const char* error_="";
};
int test_activity_boundary();
}
