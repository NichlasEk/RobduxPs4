#include "web_bridge.h"
#include "framework.h"
#include <cassert>
#include <fstream>
#include <cstring>
#include <unistd.h>
#include <sys/stat.h>
namespace {
std::string test_directory;
std::string read(const std::string& p);
jobject callbacks[2],availability_handler=nullptr;int subscriptions=0,signals=0,closed=0,initializations=0;
std::string S(JNIEnv* e,jstring s){auto p=e->GetStringUTFChars(s,nullptr);std::string v=p;e->ReleaseStringUTFChars(s,p);return v;}
#define GETTER(fn,value) jstring fn(JNIEnv* e,jclass){assert(initializations==0);return e->NewStringUTF(value);}
std::string availability(JNIEnv* e){auto c=e->FindClass("com/roblox/universalapp/messagebus/RequestHandlerRaw");return S(e,(jstring)e->CallObjectMethod(availability_handler,e->GetMethodID(c,"run","(Ljava/lang/String;)Ljava/lang/String;"),e->NewStringUTF("{}")));}
void initialize(JNIEnv* e,jclass cls){assert(subscriptions==2&&initializations==0&&availability_handler);assert(e->IsSameObject(cls,e->FindClass("com/roblox/protocols/webview/WebViewProtocol")));assert(availability(e)=="{\"fixtureAvailable\":false}");++initializations;}
void set_handler(JNIEnv* e,jclass,jstring p,jstring method,jobject handler){assert(S(e,p)=="FixtureWeb"&&S(e,method)=="isAvailable"&&initializations==0);availability_handler=e->NewGlobalRef(handler);}
GETTER(available_key,"fixtureAvailable") GETTER(available_id,"isAvailable")
GETTER(protocol,"FixtureWeb") GETTER(open_id,"open") GETTER(close_id,"close") GETTER(closed_id,"closed") GETTER(url_key,"fixtureUrl") GETTER(title_key,"fixtureTitle")
jstring compose(JNIEnv* e,jclass cls,jstring p,jstring method){assert(e->IsSameObject(cls,e->FindClass("com/roblox/universalapp/messagebus/MessageBus")));return e->NewStringUTF((S(e,p)+"."+S(e,method)).c_str());}
jobject subscribe(JNIEnv* e,jclass,jstring key,jobject cb,jboolean flag){assert(!flag&&subscriptions<2);assert(S(e,key)==(subscriptions?"FixtureWeb.close":"FixtureWeb.open"));callbacks[subscriptions++]=e->NewGlobalRef(cb);auto c=e->FindClass("com/roblox/universalapp/messagebus/Connection");return e->NewObject(c,e->GetMethodID(c,"<init>","(J)V"),jlong(42));}
jboolean connected(JNIEnv*,jclass,jlong value){return value==42;}
void signal_js(JNIEnv* e,jclass cls,jstring value){assert(e->IsSameObject(cls,e->FindClass("com/roblox/protocols/webview/WebViewProtocol")));assert(S(e,value)=="{\"fixture\":true}");assert(read(test_directory+"/out-00000004.msg").find("\"state\":\"started\"")!=std::string::npos);usleep(25000);++signals;}
void publish(JNIEnv* e,jclass,jstring key,jstring value){assert(S(e,key)=="FixtureWeb.closed"&&S(e,value)=="{}");++closed;}
void* resolve(const char* name){
 std::string n=name;auto suffix=n.substr(n.find_last_of('_')+1);
#define R(k,fn) if(suffix==k)return reinterpret_cast<void*>(fn)
 R("getAvailableKey",available_key);R("getIsAvailableId",available_id);R("setRequestHandlerRaw",set_handler);R("initializeAndroidWebViewProtocol",initialize);R("getProtocolName",protocol);R("getOpenWindowId",open_id);R("getCloseWindowId",close_id);R("getHandleWindowCloseId",closed_id);R("getUrlKey",url_key);R("getTitleKey",title_key);R("getMessageId",compose);R("doSubscribeRaw",subscribe);R("isConnected",connected);R("signalJavascriptCallback",signal_js);R("publishRaw",publish);
 return nullptr;
}
std::string read(const std::string& p){std::ifstream in(p);return {std::istreambuf_iterator<char>(in),{}};}
}
int main(){
 jnivm::VM vm(false,true);cordial::register_bootstrap_framework(vm.GetEnv().get(),{});auto* e=vm.GetJNIEnv();
 char temp[]="/tmp/cordial-web-XXXXXX";assert(mkdtemp(temp));std::string dir=temp;test_directory=dir;
 cordial::WebBridge missing(vm.GetEnv().get());
 assert(!missing.arm([](const char* name)->void*{if(std::strstr(name,"initializeAndroidWebViewProtocol"))return nullptr;return resolve(name);},dir));
 assert(initializations==0&&subscriptions==0);
 cordial::WebBridge bridge(vm.GetEnv().get());assert(!bridge.poll());assert(bridge.arm(resolve,dir));assert(!bridge.arm(resolve,dir));assert(initializations==1);
 auto cls=e->FindClass("com/roblox/universalapp/messagebus/RawCallback");auto run=e->GetMethodID(cls,"run","(Ljava/lang/String;)V");assert(run);
 e->CallVoidMethod(callbacks[0],run,e->NewStringUTF("{\"fixtureUrl\":\"https://www.roblox.com/\"}"));assert(bridge.poll());
 assert(read(dir+"/out-00000000.msg")=="vocabulary\nfixtureUrl\nfixtureTitle");assert(read(dir+"/out-00000001.msg")=="availability\nfalse");assert(read(dir+"/out-00000002.msg").find("open\n")==0);
 std::ofstream(dir+"/browser-ready")<<"1\n";assert(availability(e)=="{\"fixtureAvailable\":true}");
 struct stat st{};assert(!stat((dir+"/out-00000001.msg").c_str(),&st)&&(st.st_mode&0777)==0600);
 std::ofstream(dir+"/in-00000000.msg")<<"bridge\n{\"fixture\":true}";
 std::ofstream(dir+"/in-00000001.msg")<<"closed\n{}";assert(bridge.poll()&&signals==1&&closed==1);
 assert(read(dir+"/out-00000003.msg")=="availability\ntrue");
 auto timing=read(dir+"/out-00000005.msg");assert(timing.find("\"state\":\"returned\"")!=std::string::npos);
 auto elapsed=timing.find("\"elapsed_ms\":");assert(elapsed!=std::string::npos&&std::stoll(timing.substr(elapsed+13))>=20);
 std::ofstream(dir+"/in-00000002.msg")<<"arbitrary\n{}";assert(!bridge.poll()&&signals==1&&closed==1);
 unlink((dir+"/in-00000002.msg").c_str());unlink((dir+"/out-00000000.msg").c_str());unlink((dir+"/out-00000001.msg").c_str());for(int n=2;n<8;++n){char name[64];snprintf(name,sizeof(name),"/out-%08d.msg",n);unlink((dir+name).c_str());}unlink((dir+"/browser-ready").c_str());assert(!rmdir(dir.c_str()));
 assert(!e->ExceptionCheck());puts("PASS WebView lifecycle initialization order, missing-init rejection, JNI subscriptions, callback queue, private transport, bridge/close dispatch and invalid operation rejection");
}
