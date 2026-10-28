#pragma once
#include <jnivm.h>
#include <deque>
#include <functional>
namespace cordial {
struct WebEvents {std::mutex mutex;std::deque<std::pair<std::string,std::string>> pending;bool failed=false;};
void register_web_classes(jnivm::ENV*);
// Diagnostic filesystem transport for shad. No PS4 system browser claim.
class WebBridge {
    jnivm::ENV* env_;std::shared_ptr<WebEvents> events_=std::make_shared<WebEvents>();
    std::vector<jobject> roots_;void* signal_=nullptr;void* publish_=nullptr;
    std::string closed_id_,directory_;unsigned outgoing_=0,incoming_=0;
    bool armed_=false;const char* error_="";
public:
    explicit WebBridge(jnivm::ENV* env):env_(env){}
    bool arm(const std::function<void*(const char*)>& resolve,const std::string& directory);
    bool poll();
    unsigned deliveries()const{return incoming_;}
    const char* error()const{return error_;}
};
}
