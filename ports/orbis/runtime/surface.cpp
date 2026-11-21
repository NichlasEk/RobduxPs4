#include "surface_trace.h"
#include "surface.h"
#include "window.h"
#include <string>
#include <jnivm.h>
#include <cerrno>
#include <mutex>
namespace {
struct NativeError {int saved=errno;~NativeError(){errno=saved;}};
void acquire_window(void* window){cordial_window_acquire(window);}
void* from_surface(JNIEnv* env,jobject object){
    cordial::surface_trace("window-from-surface",0,0,0,__builtin_return_address(0));
    NativeError saved;if(!env||!object||env->ExceptionCheck())return nullptr;
    try{
        auto* context=jnivm::ENV::FromJNIEnv(env);
        auto value=jnivm::JNITypes<std::shared_ptr<jnivm::Object>>::JNICast(context,object);
        auto surface=std::dynamic_pointer_cast<cordial::Surface>(value);
        auto *window=surface?surface->acquire():nullptr;
        cordial::surface_trace("window-return",0,0,window!=nullptr,__builtin_return_address(0));
        return window;
    }catch(const std::exception&){return nullptr;}
}
}
namespace cordial {
Surface::Surface(void* peer){if(cordial_window_acquire(peer))window=peer;}
Surface::~Surface(){release();}
void Surface::release(){NativeError saved;std::lock_guard<std::mutex> lock(mutex);if(window){cordial_window_release(window);window=nullptr;}}
jboolean Surface::isValid(){std::lock_guard<std::mutex> lock(mutex);return window?JNI_TRUE:JNI_FALSE;}
void* Surface::acquire(){std::lock_guard<std::mutex> lock(mutex);return window&&cordial_window_acquire(window)?window:nullptr;}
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
