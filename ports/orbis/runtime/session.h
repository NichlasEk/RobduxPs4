#pragma once
#include <jnivm.h>
#include <functional>
#include <cstdio>
namespace cordial {
struct SessionIdentity {jlong id=0;jint membership=0;bool under13=false,subscription=false;std::string username,display,country;};
SessionIdentity session_identity();
class SessionBoundary {
 jnivm::ENV* env_;void* get_=nullptr;void* set_=nullptr;void* user_=nullptr;jobject cookie_handler_=nullptr;std::string directory_;FILE* report_;bool ready_=false;
public:
 SessionBoundary(jnivm::ENV*,const std::function<void*(const char*)>&,std::string,FILE*);
 ~SessionBoundary();
 bool register_cookie_handler(void* update_fn);
 bool take_dirty();
 bool restore(); // after AppBridge init, before Lua AppDM start
 bool save(); // controlling thread only; never inside an engine callback
};
bool session_cookie_header(const std::string&,std::string&);
}
