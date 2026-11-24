#include "cordial_identity_diagnostic.h"
#include "session.h"
#include "session_identity_json.h"
#include <array>
#include <mutex>
#include <set>
#include <fstream>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
using namespace jnivm;
namespace cordial {
namespace {
constexpr size_t limit=1024*1024;
const char* hosts[]={"roblox.com",".roblox.com","apis.roblox.com","auth.roblox.com"};
struct State {std::mutex mutex;SessionIdentity identity;std::string notification;bool logout=false;bool dirty=false;};
std::shared_ptr<State> state=std::make_shared<State>();
class SessionUser:public Object{};
class SessionSettings:public Object{};
class CookieProtocol:public Object{};
class OnSetCookieHandler:public Object {
public:
 // Never read or log cookie values or URL query parameters.
 static void onSetCookie(ENV*,Object*,std::shared_ptr<Array<String>>,std::shared_ptr<String>){
  std::lock_guard<std::mutex> lock(state->mutex);
  state->dirty=true;
 }
};
std::string read_file(const std::string& path){
 std::ifstream f(path,std::ios::binary);if(!f)return {};
 std::string s;char block[4096];while(f){f.read(block,sizeof(block));s.append(block,(size_t)f.gcount());if(s.size()>limit)return {};}
 return s;
}
bool store(const std::string& path,const std::string& data){
 struct stat existing{};if(::stat(path.c_str(),&existing)==0&&existing.st_size==(off_t)data.size()&&read_file(path)==data)return true;
 std::string tmp=path+".tmp";int fd=::open(tmp.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0600);if(fd<0)return false;
 size_t n=0;while(n<data.size()){ssize_t w=::write(fd,data.data()+n,data.size()-n);if(w<=0){::close(fd);::unlink(tmp.c_str());return false;}n+=(size_t)w;}
 bool ok=::fsync(fd)==0;ok=(::close(fd)==0)&&ok;
 if(ok)ok=::rename(tmp.c_str(),path.c_str())==0;
 if(!ok)::unlink(tmp.c_str());return ok;
}
void load_identity(const std::string& raw){
 if(raw.size()<18||raw.compare(0,4,"RSI1"))return;
 SessionIdentity id;size_t p=4;
 auto take=[&](void* out,size_t n){if(n>raw.size()-p)return false;std::memcpy(out,raw.data()+p,n);p+=n;return true;};
 unsigned char under=0,sub=0;
 if(!take(&id.id,8)||!take(&id.membership,4)||!take(&under,1)||!take(&sub,1)||id.id<=0||under>1||sub>1)return;
 id.under13=under;id.subscription=sub;
 for(auto* s:{&id.username,&id.display,&id.country}){uint32_t n=0;if(!take(&n,4)||n>4096||n>raw.size()-p)return;s->assign(raw.data()+p,n);p+=n;if(s->find('\0')!=std::string::npos)return;}
 if(p!=raw.size()||id.username.empty())return;
 std::lock_guard<std::mutex> lock(state->mutex);state->identity=std::move(id);
}
bool has_auth_cookie(const std::string& header){
 size_t at=0;
 while(at<header.size()){
  size_t end=header.find("; ",at);if(end==std::string::npos)end=header.size();
  constexpr size_t name_size=sizeof(".ROBLOSECURITY=")-1;
  if(end-at>name_size&&header.compare(at,name_size,".ROBLOSECURITY=")==0)return true;
  if(end==header.size())break;at=end+2;
 }return false;
}
struct Frame {JNIEnv* e;explicit Frame(JNIEnv* p):e(p){if(e->PushLocalFrame(16)<0)throw std::runtime_error("session JNI frame");}~Frame(){e->PopLocalFrame(nullptr);}};
}
SessionIdentity session_identity(){std::lock_guard<std::mutex> lock(state->mutex);return state->identity;}
bool session_cookie_header(const std::string& raw,std::string& out){
 out.clear();if(raw.size()>limit||raw.find('\0')!=std::string::npos)return false;
 size_t at=0;
 while(at<raw.size()){
  size_t end=raw.find("; ",at);if(end==std::string::npos)end=raw.size();
  std::string record=raw.substr(at,end-at);std::vector<std::string> fields;size_t p=0;
  for(;;){size_t q=record.find('\t',p);fields.push_back(record.substr(p,q==std::string::npos?q:q-p));if(q==std::string::npos)break;p=q+1;}
  if(fields.size()!=7||fields[5].empty()||fields[5].find_first_of("=;\r\n")!=std::string::npos||fields[6].find_first_of(";\r\n")!=std::string::npos)return false;
  if(!out.empty())out+="; ";out+=fields[5]+"="+fields[6];at=end==raw.size()?end:end+2;
 }
 return true;
}
SessionBoundary::SessionBoundary(ENV* env,const std::function<void*(const char*)>& resolve,std::string directory,FILE* report):env_(env),directory_(std::move(directory)),report_(report){
 state=std::make_shared<State>();
 // Native launches do not run the host session_store.py conversion step.
 // A present JSON snapshot (including an empty logout tombstone) is authoritative.
 struct stat snapshot{};
 if(::stat((directory_+"/identity.json").c_str(),&snapshot)==0){
  SessionIdentity identity;
  if(SessionJson(read_file(directory_+"/identity.json")).parse(identity))state->identity=std::move(identity);
 }else load_identity(read_file(directory_+"/identity-bootstrap"));
 get_=resolve("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeGetCookiesForDomain");
 set_=resolve("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetMultipleCookies");
 user_=resolve("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetUserId");
 env->GetClass<SessionSettings>("com/roblox/engine/jni/NativeSettingsInterface");
 auto c=env->GetClass<SessionUser>("com/roblox/engine/jni/user/NativeUserJavaInterface");
 c->Hook(env,"getUserId",[](ENV*,Class*)->jlong{return session_identity().id;});
 c->Hook(env,"getUsername",[](ENV*,Class*){return std::make_shared<String>(session_identity().username);});
 c->Hook(env,"getDisplayName",[](ENV*,Class*){return std::make_shared<String>(session_identity().display);});
 c->Hook(env,"getAlternateName",[](ENV*,Class*){return std::make_shared<String>(std::string());});
 c->Hook(env,"getPlatformName",[](ENV*,Class*){return std::make_shared<String>(cordial_identity_diagnostic.enabled?(cordial_identity_diagnostic.android_profile?"Android":"Windows"):"");});
 c->Hook(env,"getTheme",[](ENV*,Class*){return std::make_shared<String>(std::string("Dark"));});
 c->Hook(env,"getIsUnder13",[](ENV*,Class*)->jboolean{return session_identity().under13;});
 c->Hook(env,"getMembershipType",[](ENV*,Class*)->jint{return session_identity().membership;});
 c->Hook(env,"getHasRobloxSubscription",[](ENV*,Class*)->jboolean{return session_identity().subscription;});
 env->GetClass<CookieProtocol>("com/roblox/universalapp/cookie/JNICookieProtocol");
 auto ch=env->GetClass<OnSetCookieHandler>("com/roblox/universalapp/cookie/JNICookieProtocol$OnSetCookieHandler");
 ch->HookInstanceFunction(env,"onSetCookie",&OnSetCookieHandler::onSetCookie);
 auto gl=env->GetClass("com/roblox/engine/jni/NativeGLJavaInterface");
 gl->Hook(env,"onDataModelNotificationCallback",[](ENV*,Class*,std::shared_ptr<String> kind,std::shared_ptr<String> data){
  if(!kind)return;std::lock_guard<std::mutex> lock(state->mutex);
  if(*kind=="DID_LOG_IN"||*kind=="DID_SIGN_UP"||*kind=="DID_SWITCH_ACCOUNT"){
   if(data&&data->size()<=16384){state->notification=*data;state->logout=false;state->dirty=true;}
  }else if(*kind=="DID_LOG_OUT"||*kind=="LUA_UNAUTHORIZED_LOG_OUT"){
   state->identity={};state->notification.clear();state->logout=true;state->dirty=true;
  }
 });
}
SessionBoundary::~SessionBoundary(){
 if(cookie_handler_&&env_){auto* e=env_->GetJNIEnv();if(e)e->DeleteGlobalRef(cookie_handler_);}
}
bool SessionBoundary::register_cookie_handler(void* update_fn){
 if(!update_fn||!env_)return false;
 try{
  auto* e=env_->GetJNIEnv();Frame frame(e);
  auto cls=e->FindClass("com/roblox/universalapp/cookie/JNICookieProtocol");
  if(!cls||e->ExceptionCheck())return false;
  auto handler=std::make_shared<OnSetCookieHandler>();
  auto local=JNITypes<std::shared_ptr<OnSetCookieHandler>>::ToJNIType(env_,handler);
  if(cookie_handler_){e->DeleteGlobalRef(cookie_handler_);cookie_handler_=nullptr;}
  cookie_handler_=e->NewGlobalRef(local);
  if(!cookie_handler_||e->ExceptionCheck())return false;
  reinterpret_cast<void(*)(JNIEnv*,jclass,jobject)>(update_fn)(e,cls,cookie_handler_);
  return !e->ExceptionCheck();
 }catch(...){return false;}
}
bool SessionBoundary::take_dirty(){
 std::lock_guard<std::mutex> lock(state->mutex);
 bool was=state->dirty;state->dirty=false;return was;
}
bool SessionBoundary::restore(){
 ready_=false;
 if(!get_||!set_)return false;
 try{
  auto* e=env_->GetJNIEnv();Frame frame(e);auto c=e->FindClass("com/roblox/engine/jni/NativeSettingsInterface");if(!c)return false;
  unsigned restored=0;bool has_session=false;
  for(unsigned i=0;i<4;++i){
   std::string value=read_file(directory_+"/cookies-"+std::to_string(i));if(value.empty())continue;
   if(value.find_first_of("\r\n\t")!=std::string::npos||value.find('\0')!=std::string::npos)return false;
   has_session|=has_auth_cookie(value);
   auto domain=e->NewStringUTF(hosts[i]),cookies=e->NewStringUTF(value.c_str());
   reinterpret_cast<void(*)(JNIEnv*,jclass,jstring,jstring)>(set_)(e,c,domain,cookies);
   if(e->ExceptionCheck())return false;
   auto back=reinterpret_cast<jstring(*)(JNIEnv*,jclass,jstring)>(get_)(e,c,domain);
   if(e->ExceptionCheck()||!back)return false;
   auto chars=e->GetStringUTFChars(back,nullptr);if(!chars)return false;
   std::string observed;bool valid=session_cookie_header(chars,observed);e->ReleaseStringUTFChars(back,chars);
   auto pairs=[](const std::string& h){std::set<std::string> result;size_t p=0;while(p<h.size()){size_t q=h.find("; ",p);result.insert(h.substr(p,q==std::string::npos?q:q-p));if(q==std::string::npos)break;p=q+2;}return result;};
   auto actual=pairs(observed);for(const auto& wanted:pairs(value))if(!actual.count(wanted))valid=false;
   e->DeleteLocalRef(back);if(!valid)return false;
   e->DeleteLocalRef(domain);e->DeleteLocalRef(cookies);++restored;
  }
  if(!has_session){std::lock_guard<std::mutex> lock(state->mutex);state->identity={};}
  auto identity=session_identity();
  if(identity.id>0){
   if(!user_)return false;
   auto uid=e->NewStringUTF(std::to_string(identity.id).c_str());
   if(!uid||e->ExceptionCheck())return false;
   reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(user_)(e,c,uid);
   e->DeleteLocalRef(uid);if(e->ExceptionCheck())return false;
   std::fprintf(report_,"SESSION native user supplied; authentication unverified\n");
  }
  ready_=true;std::fprintf(report_,"SESSION restore domains=%u identity_present=%d auth_cookie_present=%d; authentication unverified\n",restored,session_identity().id>0,has_session);return true;
 }catch(...){return false;}
}
bool SessionBoundary::save(){
 if(!ready_)return false;
 try{
  bool logout;std::string identity;
  {std::lock_guard<std::mutex> lock(state->mutex);logout=state->logout;identity=state->notification;}
  if(logout){
   std::lock_guard<std::mutex> lock(state->mutex);
   if(!state->logout)return false;
   if(!store(directory_+"/identity.json",""))return false;
   ::unlink((directory_+"/identity-bootstrap").c_str());
   for(unsigned i=0;i<4;++i)if(!store(directory_+"/cookies-"+std::to_string(i),""))return false;
   return true;
  }
  auto* e=env_->GetJNIEnv();Frame frame(e);auto c=e->FindClass("com/roblox/engine/jni/NativeSettingsInterface");if(!c)return false;
  std::array<std::string,4> headers;
  for(unsigned i=0;i<4;++i){
   auto domain=e->NewStringUTF(hosts[i]);auto value=reinterpret_cast<jstring(*)(JNIEnv*,jclass,jstring)>(get_)(e,c,domain);
   if(e->ExceptionCheck())return false;
   if(!value)return false;
   std::string raw;if(value){auto text=e->GetStringUTFChars(value,nullptr);if(!text)return false;raw=text;e->ReleaseStringUTFChars(value,text);}
   std::string header;if(!session_cookie_header(raw,header))return false;
   // Do not erase a saved jar during startup/transient empty getter results.
   // Explicit logout notifications above remain authoritative and clear it.
   const auto previous=read_file(directory_+"/cookies-"+std::to_string(i));
   if((header.empty()&&!previous.empty())||(has_auth_cookie(previous)&&!has_auth_cookie(header)))return false;
   headers[i]=std::move(header);
   e->DeleteLocalRef(domain);if(value)e->DeleteLocalRef(value);
  }
  // Validate every getter before changing any domain's snapshot.
  // Serialize with logout callbacks so an older capture cannot resurrect logout.
  std::lock_guard<std::mutex> lock(state->mutex);
  if(state->logout||state->notification!=identity)return false;
  for(unsigned i=0;i<4;++i)if(!store(directory_+"/cookies-"+std::to_string(i),headers[i]))return false;
  if(!identity.empty()&&!store(directory_+"/identity.json",identity))return false;
  return true;
 }catch(...){return false;}
}
}
