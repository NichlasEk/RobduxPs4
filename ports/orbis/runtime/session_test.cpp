#include "cordial_identity_diagnostic.h"
#include "session.h"
#include "session_identity_json.h"
#include "framework.h"
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>
#include <cstring>
using namespace cordial;
static unsigned sets;
static bool wrong,drop_get,auth;
static unsigned users;
static unsigned get_calls,fail_get_call;
static void set_user(JNIEnv* e,jclass,jstring value){auto p=e->GetStringUTFChars(value,nullptr);wrong|=std::strcmp(p,"42")!=0;e->ReleaseStringUTFChars(value,p);++users;}
static jstring get(JNIEnv* e,jclass,jstring){if(++get_calls==fail_get_call)return nullptr;if(drop_get)return e->NewStringUTF("");if(auth)return e->NewStringUTF(".roblox.com\tTRUE\t/\tTRUE\t0\t.ROBLOSECURITY\tdummy-test");return e->NewStringUTF("#HttpOnly_.roblox.com\tTRUE\t/\tTRUE\t0\ta\tb; .roblox.com\tTRUE\t/\tFALSE\t0\tc\td");}
static void set(JNIEnv* e,jclass,jstring,jstring value){auto p=e->GetStringUTFChars(value,nullptr);wrong|=std::strcmp(p,auth?".ROBLOSECURITY=dummy-test":"a=b; c=d")!=0;e->ReleaseStringUTFChars(value,p);++sets;}
static std::string read(const std::string& p){std::ifstream f(p);return {std::istreambuf_iterator<char>(f),{}};}
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL session test line=%d\n",__LINE__);return 1;}}while(0)
int main(){
 for(const char* version:{"2.742.1059","2..0.1059","2.742.0.1059\n","2.742.0.x"}){
  bool rejected=false;try{cordial_identity_diagnostic.configure(version,31935);}catch(const std::invalid_argument&){rejected=true;}
  CHECK(rejected&&!cordial_identity_diagnostic.enabled);
 }
 std::string out;CHECK(session_cookie_header("",out)&&out.empty());
 CHECK(!session_cookie_header("not-a-netscape-record",out));
 CHECK(!session_cookie_header("x\tTRUE\t/\tTRUE\t0\ta\tb\n",out));
 char dir[]="/tmp/cordial-session-XXXXXX";CHECK(mkdtemp(dir));std::string path=dir;
 jnivm::VM vm(true,true);vm.initialize();auto env=vm.GetEnv();register_bootstrap_framework(env.get(),{});
 auto resolve=[](const char* name)->void*{if(std::strstr(name,"nativeSetUserId"))return reinterpret_cast<void*>(&set_user);return std::strstr(name,"nativeGet")?reinterpret_cast<void*>(&get):reinterpret_cast<void*>(&set);};
 std::string identity="RSI1";int64_t id=42;int32_t membership=1;unsigned char flags[2]={1,0};
 identity.append(reinterpret_cast<char*>(&id),8);identity.append(reinterpret_cast<char*>(&membership),4);identity.append(reinterpret_cast<char*>(flags),2);
 for(const char* v:{"Dummy","Display","SE"}){uint32_t n=std::strlen(v);identity.append(reinterpret_cast<char*>(&n),4);identity.append(v,n);}
 {std::ofstream f(path+"/identity-bootstrap",std::ios::binary);f.write(identity.data(),identity.size());}
 SessionBoundary first(env.get(),resolve,path,stdout);CHECK(session_identity().id==42&&session_identity().under13&&session_identity().username=="Dummy");
CHECK(first.restore()&&sets==0&&session_identity().id==0);CHECK(first.save());
 struct stat st{};CHECK(stat((path+"/cookies-0").c_str(),&st)==0&&(st.st_mode&0777)==0600);
 CHECK(read(path+"/cookies-0")=="a=b; c=d");
 // Restore is an actual setter call with header-form data, not the getter format.
 CHECK(first.restore()&&sets==4&&!wrong);
 drop_get=true;CHECK(!first.restore());CHECK(!first.save());drop_get=false;CHECK(first.restore());
 // A restored account must reach the engine's own user slot, not only mirrors.
 auth=true;for(unsigned i=0;i<4;++i){std::ofstream f(path+"/cookies-"+std::to_string(i));f<<".ROBLOSECURITY=dummy-test";}
 SessionBoundary authenticated(env.get(),resolve,path,stdout);
 CHECK(authenticated.restore()&&users==1&&!wrong&&session_identity().id==42);
 static jobject registered_handler=nullptr;
 auto hook_cookie=[](JNIEnv* e,jclass,jobject h){registered_handler=e->NewGlobalRef(h);};
 CHECK(authenticated.register_cookie_handler(reinterpret_cast<void*>(+hook_cookie))&&registered_handler!=nullptr);
 {
  auto e=env->GetJNIEnv();
  auto hc=e->GetObjectClass(registered_handler);CHECK(hc);
  auto m=e->GetMethodID(hc,"onSetCookie","([Ljava/lang/String;Ljava/lang/String;)V");CHECK(m);
  auto s_cls=e->FindClass("java/lang/String");
  auto arr=e->NewObjectArray(0,s_cls,nullptr);
  auto u=e->NewStringUTF("https://apis.roblox.com/browser-tracker-api/device/initialize");
  CHECK(!authenticated.take_dirty());
  e->CallVoidMethod(registered_handler,m,arr,u);
  CHECK(!e->ExceptionCheck()&&authenticated.take_dirty()&&!authenticated.take_dirty());
  e->DeleteGlobalRef(registered_handler);registered_handler=nullptr;
 }
 {auto e=env->GetJNIEnv();auto c=e->FindClass("com/roblox/engine/jni/user/NativeUserJavaInterface");auto m=e->GetStaticMethodID(c,"getPlatformName","()Ljava/lang/String;");CHECK(m);
 auto get_platform=[&](){auto v=(jstring)e->CallStaticObjectMethod(c,m);auto p=e->GetStringUTFChars(v,nullptr);std::string result=p;e->ReleaseStringUTFChars(v,p);e->DeleteLocalRef(v);return result;};
 CHECK(get_platform().empty());cordial_identity_diagnostic.configure("2.742.0.1059",31935);CHECK(get_platform()=="Windows");cordial_identity_diagnostic.configure("2.742.0.1059",8192,true);CHECK(get_platform()=="Android");cordial_identity_diagnostic={};CHECK(get_platform().empty());}
 auto missing_user=[&](const char* name)->void*{return std::strstr(name,"nativeSetUserId")?nullptr:resolve(name);};
 SessionBoundary missing(env.get(),missing_user,path,stdout);CHECK(!missing.restore()&&!missing.save()&&users==1);
 auto e=env->GetJNIEnv();auto c=e->FindClass("com/roblox/engine/jni/NativeGLJavaInterface");
 auto method=e->GetStaticMethodID(c,"onDataModelNotificationCallback","(Ljava/lang/String;Ljava/lang/String;)V");CHECK(method);
 auto kind=e->NewStringUTF("DID_LOG_IN"),data=e->NewStringUTF("{\"dummy\":true}");
 e->CallStaticVoidMethod(c,method,kind,data);CHECK(!e->ExceptionCheck()&&first.save());CHECK(read(path+"/identity.json")=="{\"dummy\":true}");
 // Empty or failed getters cannot destroy an existing authenticated snapshot.
 drop_get=true;CHECK(!first.save());drop_get=false;
 for(unsigned i=0;i<4;++i)CHECK(read(path+"/cookies-"+std::to_string(i))==".ROBLOSECURITY=dummy-test");
 get_calls=0;fail_get_call=4;CHECK(!first.save());fail_get_call=0;
 auth=false;CHECK(!first.save());auth=true;
 for(unsigned i=0;i<4;++i)CHECK(read(path+"/cookies-"+std::to_string(i))==".ROBLOSECURITY=dummy-test");
 // A native login must survive reconstruction without the host Python helper.
 const std::string login=R"({"userId":42,"membershipType":1,"isUnder13":true,"username":"Dummy","displayName":"D\u00e4\ud83d\ude00","countryCode":"SE","extra":{"a":[1,null,false]}})";
 auto logged=e->NewStringUTF(login.c_str());e->CallStaticVoidMethod(c,method,kind,logged);CHECK(first.save());
 unlink((path+"/identity-bootstrap").c_str());
 SessionBoundary restarted(env.get(),resolve,path,stdout);CHECK(restarted.restore()&&session_identity().id==42&&session_identity().username=="Dummy"&&session_identity().display=="Dä😀");
 for(const char* bad:{"{}",R"({"userId":true})",R"({"userId":42,"membershipType":1,"isUnder13":false,"username":"a","userId":43})",R"({"userId":9223372036854775808,"membershipType":1,"isUnder13":false,"username":"a"})",R"({"userId":42,"membershipType":1,"isUnder13":false,"username":"\ud800"})"}){SessionIdentity parsed;CHECK(!SessionJson(bad).parse(parsed));}
 auto logout=e->NewStringUTF("LUA_UNAUTHORIZED_LOG_OUT");e->CallStaticVoidMethod(c,method,logout,data);CHECK(!e->ExceptionCheck()&&first.save());
 CHECK(read(path+"/identity.json").empty()&&session_identity().id==0);
 {std::ofstream f(path+"/identity-bootstrap",std::ios::binary);f.write(identity.data(),identity.size());}
 SessionBoundary logged_out(env.get(),resolve,path,stdout);CHECK(session_identity().id==0);
 unlink((path+"/identity-bootstrap").c_str());
 for(unsigned i=0;i<4;++i){auto p=path+"/cookies-"+std::to_string(i);CHECK(read(p).empty());unlink(p.c_str());}
 unlink((path+"/identity.json").c_str());CHECK(rmdir(path.c_str())==0);
 std::puts("PASS session cookie conversion/restore/capture/logout/private atomic files");
}
