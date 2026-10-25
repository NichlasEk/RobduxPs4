#include "surface.h"
#include "window.h"
#include <string>
#include <jnivm.h>
#include <cerrno>
#include <mutex>
namespace {
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
class Surface : public jnivm::Object {
    std::mutex mutex;
    void* window=nullptr;
public:
    Surface()=default;
    explicit Surface(void* peer){if(cordial_window_acquire(peer))window=peer;}
    ~Surface(){release();}
    void release(){
        NativeError saved;std::lock_guard<std::mutex> lock(mutex);
        if(window){cordial_window_release(window);window=nullptr;}
    }
    jboolean isValid(){std::lock_guard<std::mutex> lock(mutex);return window?JNI_TRUE:JNI_FALSE;}
    void* acquire(){
        std::lock_guard<std::mutex> lock(mutex);
        return window&&cordial_window_acquire(window)?window:nullptr;
    }
};
void acquire_window(void* window){cordial_window_acquire(window);}
void* from_surface(JNIEnv* env,jobject object){
    NativeError saved;if(!env||!object||env->ExceptionCheck())return nullptr;
    try{
        auto* context=jnivm::ENV::FromJNIEnv(env);
        auto value=jnivm::JNITypes<std::shared_ptr<jnivm::Object>>::JNICast(context,object);
        auto surface=std::dynamic_pointer_cast<Surface>(value);
        return surface?surface->acquire():nullptr;
    }catch(const std::exception&){return nullptr;}
}
}
namespace cordial {
jobject create_surface(JNIEnv* env,void* window){
    NativeError saved;if(!env||!window||env->ExceptionCheck())return nullptr;
    try{
        auto* context=jnivm::ENV::FromJNIEnv(env);
        auto type=context->GetClass<Surface>("android/view/Surface");
        type->Hook(context,"release",&Surface::release);
        type->Hook(context,"isValid",&Surface::isValid);
        auto surface=std::make_shared<Surface>(window);
        if(!surface->isValid())return nullptr;
        return jnivm::JNITypes<Surface>::ToJNIType(context,surface);
    }catch(const std::exception&){return nullptr;}
}
Symbols window_symbols(){return {
    {"ANativeWindow_fromSurface",reinterpret_cast<void*>(&from_surface)},
    {"ANativeWindow_acquire",reinterpret_cast<void*>(&acquire_window)},
    {"ANativeWindow_release",reinterpret_cast<void*>(&cordial_window_release)},
    {"ANativeWindow_getWidth",reinterpret_cast<void*>(&cordial_window_width)},
    {"ANativeWindow_getHeight",reinterpret_cast<void*>(&cordial_window_height)}
};}
}
