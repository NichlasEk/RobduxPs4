#include "web_bridge.h"
#include "monotonic_clock.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
using namespace jnivm;
namespace {
constexpr const char* bus="com/roblox/universalapp/messagebus/MessageBus";
constexpr const char* protocol="com/roblox/protocols/webview/WebViewProtocol";
constexpr const char* connection="com/roblox/universalapp/messagebus/Connection";
constexpr size_t limit=256*1024;
class Connection:public Object {
public:jlong handle=0;
 static std::shared_ptr<Connection> init(ENV*,Class*,jlong handle){auto c=std::make_shared<Connection>();c->handle=handle;return c;}
};
class Callback:public Object {
public:std::shared_ptr<cordial::WebEvents> events;std::string kind;
 void run(std::shared_ptr<String> payload){
    std::lock_guard<std::mutex> lock(events->mutex);
    if(!payload||payload->size()>limit||events->pending.size()>=64){events->failed=true;return;}
    events->pending.emplace_back(kind,*payload);
 }
};
class Availability:public Object {
public:std::string directory,key;std::shared_ptr<cordial::WebEvents> events;
 std::shared_ptr<String> run(std::shared_ptr<String>){
  const bool ready=access((directory+"/browser-ready").c_str(),F_OK)==0;
  {std::lock_guard<std::mutex> lock(events->mutex);
   if(events->pending.size()>=64)events->failed=true;
   else events->pending.emplace_back("availability",ready?"true":"false");
  }
  return std::make_shared<String>("{\""+key+"\":"+(ready?"true":"false")+"}");
 }
};
struct Frame {JNIEnv* e;Frame(JNIEnv* e):e(e){if(e->PushLocalFrame(64)<0)throw std::runtime_error("web local frame");}~Frame(){e->PopLocalFrame(nullptr);}};
std::string string_value(JNIEnv* e,jstring value){
 if(!value)throw std::runtime_error("missing protocol string");
 auto v=JNITypes<std::shared_ptr<String>>::JNICast(ENV::FromJNIEnv(e),value);
 if(!v||v->empty()||v->size()>1024||v->find_first_of("\r\n")!=std::string::npos)throw std::runtime_error("invalid protocol vocabulary");return *v;
}
bool write_record(const std::string& path,const std::string& body){
 auto temp=path+".tmp";int fd=open(temp.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return false;
 size_t offset=0;while(offset<body.size()){auto n=write(fd,body.data()+offset,body.size()-offset);if(n<0&&errno==EINTR)continue;if(n<=0)break;offset+=n;}
 bool ok=close(fd)==0&&offset==body.size();if(ok)ok=rename(temp.c_str(),path.c_str())==0;if(!ok)unlink(temp.c_str());return ok;
}
std::string record_path(const std::string& dir,const char* side,unsigned index){char name[64];snprintf(name,sizeof(name),"/%s-%08u.msg",side,index);return dir+name;}
}
namespace cordial {
void register_web_classes(ENV* env){
 if(env->GetVM()->classes.count(connection))return;
 env->GetClass<Connection>(connection)->Hook(env,"<init>",&Connection::init);
 env->GetClass<Callback>("com/roblox/universalapp/messagebus/RawCallback")->Hook(env,"run",&Callback::run);
 env->GetClass<Availability>("com/roblox/universalapp/messagebus/RequestHandlerRaw")->Hook(env,"run",&Availability::run);
 env->GetClass(bus);env->GetClass(protocol);
}
bool WebBridge::arm(const std::function<void*(const char*)>& resolve,const std::string& directory){
 if(armed_){error_="web bridge already armed";return false;}directory_=directory;
 try{
  register_web_classes(env_);auto* e=env_->GetJNIEnv();Frame frame(e);
  if(e->ExceptionCheck())throw std::runtime_error("pending exception");
  auto native=[&](const char* prefix,const char* name){auto symbol=std::string(prefix)+name;auto f=resolve(symbol.c_str());if(!f)throw std::runtime_error("web export absent");return f;};
  // Resolve before subscribing; invoke only after receivers are installed.
  auto initialize=native("Java_com_roblox_protocols_webview_WebViewProtocol_","initializeAndroidWebViewProtocol");
  auto getter=[&](const char* name){return string_value(e,reinterpret_cast<jstring(*)(JNIEnv*,jclass)>(native("Java_com_roblox_protocols_webview_WebViewProtocol_",name))(e,e->FindClass(protocol)));};
  auto protocol_name=getter("getProtocolName");
  auto message_id=native("Java_com_roblox_universalapp_messagebus_MessageBus_","getMessageId");
  auto id=[&](const char* getter_name){auto method=getter(getter_name);return string_value(e,reinterpret_cast<jstring(*)(JNIEnv*,jclass,jstring,jstring)>(message_id)(e,e->FindClass(bus),e->NewStringUTF(protocol_name.c_str()),e->NewStringUTF(method.c_str())));};
  closed_id_=id("getHandleWindowCloseId");
  signal_=native("Java_com_roblox_protocols_webview_WebViewProtocol_","signalJavascriptCallback");
  publish_=native("Java_com_roblox_universalapp_messagebus_MessageBus_","publishRaw");
  auto subscribe=native("Java_com_roblox_universalapp_messagebus_MessageBus_","doSubscribeRaw");
  auto connected=native("Java_com_roblox_universalapp_messagebus_Connection_","isConnected");
  if(mkdir(directory.c_str(),0700)&&errno!=EEXIST)throw std::runtime_error("web transport directory");
  // Vocabulary is supplied by the loaded client, never guessed JSON keys.
  events_->pending.emplace_back("vocabulary",getter("getUrlKey")+"\n"+getter("getTitleKey"));
  for(auto spec:{std::make_pair("open","getOpenWindowId"),std::make_pair("close","getCloseWindowId")}){
   auto cb=std::make_shared<Callback>();cb->events=events_;cb->kind=spec.first;
   auto callback=JNITypes<std::shared_ptr<Callback>>::ToJNIType(env_,cb);roots_.push_back(e->NewGlobalRef(callback));
   auto key=id(spec.second);
   auto obj=reinterpret_cast<jobject(*)(JNIEnv*,jclass,jstring,jobject,jboolean)>(subscribe)(e,e->FindClass(bus),e->NewStringUTF(key.c_str()),callback,JNI_FALSE);
   auto conn=JNITypes<std::shared_ptr<Connection>>::JNICast(env_,obj);
   if(!conn||!conn->handle||!reinterpret_cast<jboolean(*)(JNIEnv*,jclass,jlong)>(connected)(e,e->FindClass(connection),conn->handle))throw std::runtime_error("web subscription disconnected");
   roots_.push_back(e->NewGlobalRef(obj));
  }
  auto available=std::make_shared<Availability>();available->directory=directory_;available->events=events_;
  available->key=getter("getAvailableKey");
  if(available->key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")!=std::string::npos)throw std::runtime_error("web availability key");
  auto handler=JNITypes<std::shared_ptr<Availability>>::ToJNIType(env_,available);roots_.push_back(e->NewGlobalRef(handler));
  auto set_handler=native("Java_com_roblox_universalapp_messagebus_MessageBus_","setRequestHandlerRaw");
  auto availability_id=getter("getIsAvailableId");
  reinterpret_cast<void(*)(JNIEnv*,jclass,jstring,jstring,jobject)>(set_handler)(e,e->FindClass(bus),e->NewStringUTF(protocol_name.c_str()),e->NewStringUTF(availability_id.c_str()),handler);
  if(e->ExceptionCheck())throw std::runtime_error("web request handler exception");
  // The reference bridge installs request/window receivers before initialization,
  // which can publish synchronously. Availability means transport readiness only.
  reinterpret_cast<void(*)(JNIEnv*,jclass)>(initialize)(e,e->FindClass(protocol));
  if(e->ExceptionCheck())throw std::runtime_error("web protocol initialization exception");
  armed_=true;return true;
 }catch(...){error_="web bridge arm failed (exports/subscription/transport)";return false;}
}
bool WebBridge::poll(){
 if(!armed_){error_="web bridge not armed";return false;}
 try{
  {std::lock_guard<std::mutex> lock(events_->mutex);
   if(events_->failed)throw std::runtime_error("web callback capacity");
   while(!events_->pending.empty()){
    auto& event=events_->pending.front();if(!write_record(record_path(directory_,"out",outgoing_),event.first+"\n"+event.second))throw std::runtime_error("web output write");
    ++outgoing_;events_->pending.pop_front();
   }
  }
  for(int budget=0;budget<8;++budget){
   auto path=record_path(directory_,"in",incoming_);int fd=open(path.c_str(),O_RDONLY);if(fd<0){if(errno==ENOENT)return true;throw std::runtime_error("web input open");}
   std::string body;char data[4096];ssize_t n;
   while((n=read(fd,data,sizeof(data)))>0){body.append(data,n);if(body.size()>limit)break;}close(fd);
   if(n<0||body.size()>limit)throw std::runtime_error("web input size/read");
   auto split=body.find('\n');if(split==std::string::npos)throw std::runtime_error("web input format");
   auto kind=body.substr(0,split),payload=body.substr(split+1);auto* e=env_->GetJNIEnv();Frame frame(e);
   if(e->ExceptionCheck())throw std::runtime_error("web pending exception");
   auto dispatch=[&](const char* state,long long elapsed){
    auto record=std::string("dispatch\n{\"sequence\":")+std::to_string(incoming_)+",\"state\":\""+state+"\",\"elapsed_ms\":"+std::to_string(elapsed)+"}";
    if(!write_record(record_path(directory_,"out",outgoing_),record))throw std::runtime_error("web dispatch report");
    ++outgoing_;
   };
   if(kind!="bridge"&&!(kind=="closed"&&payload=="{}"))throw std::runtime_error("web input operation");
   dispatch("started",0);const auto started=MonotonicClock::now();
   if(kind=="bridge")reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(signal_)(e,e->FindClass(protocol),e->NewStringUTF(payload.c_str()));
   else if(kind=="closed"&&payload=="{}")reinterpret_cast<void(*)(JNIEnv*,jclass,jstring,jstring)>(publish_)(e,e->FindClass(bus),e->NewStringUTF(closed_id_.c_str()),e->NewStringUTF("{}"));
   else throw std::runtime_error("web input operation");
   if(e->ExceptionCheck())throw std::runtime_error("web delivery exception");
   dispatch("returned",std::chrono::duration_cast<std::chrono::milliseconds>(MonotonicClock::now()-started).count());
   if(unlink(path.c_str()))throw std::runtime_error("web input cleanup");++incoming_;
  }return true;
 }catch(...){error_="web transport or callback failed";return false;}
}
}
