#include <android/native_window_jni.h>
#include <pthread.h>
#include <stdint.h>
struct Dimensions {ANativeWindow* window;int width,height;};
static void* worker(void* argument){
    auto* d=static_cast<Dimensions*>(argument);int error=0;
    for(int i=0;i<1000;++i){
        ANativeWindow_acquire(d->window);
        if(ANativeWindow_getWidth(d->window)!=d->width||ANativeWindow_getHeight(d->window)!=d->height)error=1;
        ANativeWindow_release(d->window);
    }
    ANativeWindow_release(d->window);
    return reinterpret_cast<void*>(static_cast<intptr_t>(error));
}
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
extern "C" int cordial_window_test(JNIEnv* env,jobject surface,int width,int height,ANativeWindow** retained){
    *retained=nullptr;
    CHECK(!ANativeWindow_fromSurface(env,nullptr));
    jstring wrong=env->NewStringUTF("not a Surface");
    CHECK(wrong&&!ANativeWindow_fromSurface(env,wrong));env->DeleteLocalRef(wrong);
    jclass clazz=env->GetObjectClass(surface);
    jmethodID release=env->GetMethodID(clazz,"release","()V");
    jmethodID valid=env->GetMethodID(clazz,"isValid","()Z");
    CHECK(clazz&&release&&valid&&env->CallBooleanMethod(surface,valid));
    jobject global=env->NewGlobalRef(surface);CHECK(global&&env->IsSameObject(surface,global));
    ANativeWindow* window=ANativeWindow_fromSurface(env,global);CHECK(window);
    ANativeWindow* second=ANativeWindow_fromSurface(env,surface);CHECK(second==window);
    ANativeWindow_release(second);
    env->DeleteGlobalRef(global);
    CHECK(ANativeWindow_getWidth(window)==width&&ANativeWindow_getHeight(window)==height);
    ANativeWindow_acquire(window);ANativeWindow_release(window);
    Dimensions dimensions{window,width,height};pthread_t a,b;
    ANativeWindow_acquire(window);
    if(pthread_create(&a,nullptr,worker,&dimensions)){ANativeWindow_release(window);return __LINE__;}
    ANativeWindow_acquire(window);
    if(pthread_create(&b,nullptr,worker,&dimensions)){ANativeWindow_release(window);pthread_join(a,nullptr);return __LINE__;}
    void *ra=nullptr,*rb=nullptr;
    CHECK(pthread_join(a,&ra)==0&&pthread_join(b,&rb)==0&&!ra&&!rb);
    env->CallVoidMethod(surface,release);
    CHECK(!env->ExceptionCheck()&&!env->CallBooleanMethod(surface,valid));
    CHECK(!ANativeWindow_fromSurface(env,surface));
    env->CallVoidMethod(surface,release); // Idempotent Surface.release.
    CHECK(!env->ExceptionCheck());
    // The reference acquired fromSurface outlives Java Surface.release.
    CHECK(ANativeWindow_getWidth(window)==width&&ANativeWindow_getHeight(window)==height);
    env->DeleteLocalRef(clazz);*retained=window;return 0;
}
