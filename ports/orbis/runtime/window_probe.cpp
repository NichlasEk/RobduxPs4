#include "android.h"
#include "surface.h"
#include "window.h"
#include <string>
#include <jnivm.h>
#include <mcpelauncher/linker.h>
#include <cstdio>
#ifdef CORDIAL_NATIVE_GL
#include "egl_abi.h"
#endif
#define CHECK(x) do{if(!(x)){std::fprintf(output,"FAIL window line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char** argv){
#ifdef CORDIAL_ORBIS
    FILE* output=std::fopen("/data/cordial-window-probe.log","w");
#else
    FILE* output=stdout;
#endif
    if(!output)return 1;std::setvbuf(output,nullptr,_IONBF,0);
    linker::init();linker::load_library("libandroid.so",cordial::android_symbols());
    linker::load_library("libc.so",cordial::libc_symbols());
    jnivm::VM vm;auto* env=vm.GetJNIEnv();
    int host_owner;
#ifdef CORDIAL_NATIVE_GL
    CHECK(cordial_egl_attach(output)==0);
    void* window=cordial_egl_native_window();
#else
    void* window=cordial_window_create(320,240,&host_owner);
#endif
    CHECK(window);int width=cordial_window_width(window),height=cordial_window_height(window);
    CHECK(width>0&&height>0);
    jobject surface=cordial::create_surface(env,window);CHECK(surface);
#ifndef CORDIAL_NATIVE_GL
    // Only the real JNI Surface now owns the fixture window.
    cordial_window_release(window);
#endif
    void* guest=linker::dlopen(argc>1?argv[1]:"/app0/libcordial_window_guest.so",2);
    if(!guest){std::fprintf(output,"FAIL window load %s\n",linker::dlerror());return 1;}
    auto run=reinterpret_cast<int(*)(JNIEnv*,jobject,int,int,void**)>(linker::dlsym(guest,"cordial_window_test"));
    void* retained=nullptr;int result=run?run(env,surface,width,height,&retained):-1;
    if(result){std::fprintf(output,"FAIL Android window guest %d\n",result);return 1;}
    CHECK(retained==window&&cordial_window_width(retained)==width&&cordial_window_height(retained)==height);
    env->DeleteLocalRef(surface);
    std::fprintf(output,"PASS NDK native-window JNI Surface/global refs/release and threaded ownership %dx%d\n",width,height);
#ifdef CORDIAL_NATIVE_GL
    linker::load_library("libGLESv2.so",cordial::gl_symbols());
    linker::load_library("libEGL.so",cordial::egl_symbols());
    void* graphics=linker::dlopen("/app0/libcordial_egl_guest.so",2);
    if(!graphics){std::fprintf(output,"FAIL window EGL load %s\n",linker::dlerror());return 1;}
    auto render=reinterpret_cast<int(*)(void*)>(linker::dlsym(graphics,"cordial_egl_test"));
    for(int cycle=0;cycle<2;++cycle){
        result=render?render(retained):-1;
        std::fprintf(output,"%s Android-owned native window EGL/GPU cycle=%d result=%d\n",result?"FAIL":"PASS",cycle,result);
        CHECK(!result&&cordial_egl_presentations()==static_cast<unsigned>(2*(cycle+1)));
        CHECK(cordial_window_width(retained)==width&&cordial_window_height(retained)==height);
    }
    CHECK(cordial_egl_detach()!=0); // Android still owns a live native reference.
    CHECK(linker::dlclose(graphics)==0);
#endif
    cordial_window_release(retained);
#ifndef CORDIAL_NATIVE_GL
    CHECK(cordial_window_width(window)<0); // Last reference really released it.
    window=cordial_window_create(640,360,&host_owner);CHECK(window);
#endif
    // A global JNI reference keeps its Surface peer alive without a local ref.
    surface=cordial::create_surface(env,window);CHECK(surface);
    jobject global=env->NewGlobalRef(surface);CHECK(global);env->DeleteLocalRef(surface);
#ifndef CORDIAL_NATIVE_GL
    cordial_window_release(window);
#else
    CHECK(cordial_egl_detach()!=0);
#endif
    auto symbols=cordial::window_symbols();
    auto from_surface=reinterpret_cast<void*(*)(JNIEnv*,jobject)>(symbols.at("ANativeWindow_fromSurface"));
    void* borrowed=from_surface(env,global);CHECK(borrowed==window);cordial_window_release(borrowed);
    env->DeleteGlobalRef(global); // Surface destructor releases its native peer.
#ifdef CORDIAL_NATIVE_GL
    CHECK(cordial_egl_detach()==0);
#endif
    CHECK(cordial_window_width(window)<0&&!env->ExceptionCheck());
    CHECK(linker::dlclose(guest)==0);
    std::fprintf(output,"PASS Android native-window ownership/JNI lifetime/final release; no client startup\n");
    if(output!=stdout)std::fclose(output);return 0;
}
