#pragma once
#include "diagnostic_report.h"
#include <jni.h>
#include <pthread.h>
#include <exception>
#include <mutex>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
extern "C" int* cordial_guest_errno();
namespace cordial::jni_call_trace {
inline FILE* output=nullptr;
inline JNINativeInterface original{};
inline std::atomic<unsigned> sequence{0};
// Record opaque method identity, not arguments, return values or object data.
// A paired exit proves the boundary returned; it does not prove engine progress.
struct Call {
    JNIEnv* env;unsigned id;const char* kind;jmethodID method;void* caller;int exceptions;
    Call(JNIEnv* e,const char* k,jmethodID m,void* c):env(e),id(sequence.fetch_add(1,std::memory_order_relaxed)),kind(k),method(m),caller(c),exceptions(std::uncaught_exceptions()) {record("enter");}
    ~Call(){record(std::uncaught_exceptions()>exceptions?"unwind":"exit");}
    void record(const char* phase){
        if(id>=20000)return;
        int saved=errno;int* cell=cordial_guest_errno();int guest=*cell;
        char thread[33]{};
#ifdef CORDIAL_ORBIS
        int error=scePthreadGetname(scePthreadSelf(),thread);
#else
        int error=pthread_getname_np(pthread_self(),thread,sizeof(thread));
#endif
        diagnostic_report(output,"JNI_CALL id=%u phase=%s kind=%s method=%p thread=%s caller=%p pending_exception=%d\n",id,phase,kind,(void*)method,error?"<unknown>":thread,caller,original.ExceptionCheck?int(original.ExceptionCheck(env)):-1);
        *cell=guest;errno=saved;
    }
};
// The variadic entry forwards to the original V function. V/A entries forward
// exactly once without reading the argument list. Include every return type;
// narrowing this to void would miss callbacks returning an object or primitive.
#define CORDIAL_JNI_CALL(Return,Name,Prefix,Receiver) \
inline Return call##Prefix##Name##V(JNIEnv* e,Receiver o,jmethodID m,va_list a){ \
    Call trace(e,#Prefix #Name "V",m,__builtin_return_address(0)); \
    return original.Call##Prefix##Name##MethodV(e,o,m,a); } \
inline Return call##Prefix##Name##A(JNIEnv* e,Receiver o,jmethodID m,jvalue* a){ \
    Call trace(e,#Prefix #Name "A",m,__builtin_return_address(0)); \
    return original.Call##Prefix##Name##MethodA(e,o,m,a); } \
inline Return call##Prefix##Name(JNIEnv* e,Receiver o,jmethodID m,...){ \
    Call trace(e,#Prefix #Name,m,__builtin_return_address(0)); \
    va_list a;va_start(a,m); \
    struct End {va_list* a;~End(){va_end(*a);}} end{&a}; \
    return original.Call##Prefix##Name##MethodV(e,o,m,a); }
#define CORDIAL_JNI_TYPES(M,Prefix,Receiver) \
 M(jobject,Object,Prefix,Receiver) M(jboolean,Boolean,Prefix,Receiver) \
 M(jbyte,Byte,Prefix,Receiver) M(jchar,Char,Prefix,Receiver) \
 M(jshort,Short,Prefix,Receiver) M(jint,Int,Prefix,Receiver) \
 M(jlong,Long,Prefix,Receiver) M(jfloat,Float,Prefix,Receiver) \
 M(jdouble,Double,Prefix,Receiver) M(void,Void,Prefix,Receiver)
CORDIAL_JNI_TYPES(CORDIAL_JNI_CALL,,jobject)
CORDIAL_JNI_TYPES(CORDIAL_JNI_CALL,Static,jclass)
#undef CORDIAL_JNI_CALL
inline void install(JNINativeInterface& table){
    // CreateEnv installs the same probe hooks for each attaching thread.
    static std::once_flag once;
    std::call_once(once,[&]{original=table;});
#define CORDIAL_JNI_INSTALL(Return,Name,Prefix,Receiver) \
    table.Call##Prefix##Name##Method=call##Prefix##Name; \
    table.Call##Prefix##Name##MethodV=call##Prefix##Name##V; \
    table.Call##Prefix##Name##MethodA=call##Prefix##Name##A;
    CORDIAL_JNI_TYPES(CORDIAL_JNI_INSTALL,,jobject)
    CORDIAL_JNI_TYPES(CORDIAL_JNI_INSTALL,Static,jclass)
#undef CORDIAL_JNI_INSTALL
}
#undef CORDIAL_JNI_TYPES
}
