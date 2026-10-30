#include "jni_call_trace.h"
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <thread>
static thread_local int guest_errno;
extern "C" int* cordial_guest_errno(){return &guest_errno;}
static int calls;
static jboolean pending(JNIEnv*){return JNI_TRUE;}
static jobject receiver=reinterpret_cast<jobject>(0x10);
static jmethodID method=reinterpret_cast<jmethodID>(0x20);
static void check(JNIEnv*,jobject o,jmethodID m){
    assert(o==receiver&&m==method&&errno==17&&guest_errno==18);++calls;
    errno=19;guest_errno=20;
}
jlong long_v(JNIEnv* e,jobject o,jmethodID m,va_list a){
    check(e,o,m);assert(va_arg(a,int)==42&&va_arg(a,double)==2.5);return 0x123456789LL;
}
jlong long_a(JNIEnv* e,jobject o,jmethodID m,jvalue* a){
    check(e,o,m);assert(a[0].i==42&&a[1].d==2.5);return 0x123456789LL;
}
jobject object_v(JNIEnv* e,jclass o,jmethodID m,va_list a){
    check(e,reinterpret_cast<jobject>(o),m);assert(va_arg(a,int)==42);return receiver;
}
void void_a(JNIEnv* e,jobject o,jmethodID m,jvalue*){check(e,o,m);throw std::runtime_error("test exception");}
jlong via_v(JNINativeInterface& t,JNIEnv* e,jobject o,jmethodID m,...){va_list a;va_start(a,m);auto r=t.CallLongMethodV(e,o,m,a);va_end(a);return r;}
static void reset(){errno=17;guest_errno=18;}
static void errors(){assert(errno==19&&guest_errno==20);}
int main(){
    FILE* log=tmpfile();assert(log);cordial::jni_call_trace::output=log;
    JNINativeInterface table{};table.ExceptionCheck=pending;table.CallLongMethodV=long_v;table.CallLongMethodA=long_a;
    table.CallStaticObjectMethodV=object_v;table.CallVoidMethodA=void_a;
    cordial::jni_call_trace::install(table);JNIEnv env{&table};
    reset();assert(table.CallLongMethod(&env,receiver,method,42,2.5)==0x123456789LL);errors();
    reset();assert(via_v(table,&env,receiver,method,42,2.5)==0x123456789LL);errors();
    jvalue args[2]{};args[0].i=42;args[1].d=2.5;
    reset();assert(table.CallLongMethodA(&env,receiver,method,args)==0x123456789LL);errors();
    reset();assert(table.CallStaticObjectMethod(&env,reinterpret_cast<jclass>(receiver),method,42)==receiver);errors();
    reset();bool caught=false;try{table.CallVoidMethodA(&env,receiver,method,args);}catch(const std::runtime_error&){caught=true;}
    assert(caught);errors();assert(calls==5);
    // Reinstalling on another environment must not replace originals with wrappers.
    std::thread other([&]{auto copy=table;cordial::jni_call_trace::install(copy);reset();assert(copy.CallLongMethodA(&env,receiver,method,args)==0x123456789LL);errors();});other.join();
    long before=ftell(log);cordial::jni_call_trace::sequence.store(20000);
    reset();assert(table.CallLongMethodA(&env,receiver,method,args)==0x123456789LL);errors();assert(ftell(log)==before);
    rewind(log);char line[1024];int enters=0,exits=0,unwinds=0;
    while(fgets(line,sizeof(line),log)){assert(strstr(line,"pending_exception=1"));enters+=strstr(line,"phase=enter")!=nullptr;exits+=strstr(line,"phase=exit")!=nullptr;unwinds+=strstr(line,"phase=unwind")!=nullptr;}
    assert(enters==6&&exits==5&&unwinds==1);fclose(log);
}
