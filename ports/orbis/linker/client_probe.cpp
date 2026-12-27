#include "../runtime/app_start_trace.h"
#include "../runtime/surface_trace.h"
#include "../runtime/cordial_identity_diagnostic.h"
#include "../runtime/tls_trace.h"
#include "../runtime/jni_call_trace.h"
#include "../runtime/file_trace.h"
#include "../runtime/asset_io_trace.h"
#include "../runtime/resource_timeline.h"
#ifdef CORDIAL_ORBIS
extern "C" void cordial_flow_start(void);
extern "C" void cordial_flow_report(void);
#endif
#include "../runtime/player_resource_events.h"
#include "../runtime/cache_permission_probe.h"
#include "../runtime/activity_directory.h"
#include "../runtime/shared_prefs.h"
#ifdef CORDIAL_ORBIS
#include "../runtime/save_cache_mount.h"
#endif
#include "../runtime/session.h"
#include "../runtime/client_bundle.h"
#include "../runtime/diagnostic_report.h"
#include "../runtime/finalizer_trace.h"
#include "../runtime/monotonic_clock.h"
#include "../runtime/game_input_seed.h"
#include "../runtime/native_gamepad.h"
#include <mcpelauncher/linker.h>
#include "../runtime/providers.h"
#include "../runtime/paths.h"
#include "../runtime/dl.h"
#include "../runtime/jump.h"
#include "../runtime/signals.h"
#include "../runtime/android.h"
#include "../runtime/framework.h"
#include "../runtime/web_bridge.h"
#include "../runtime/activity.h"
#include "../runtime/client_bootstrap.h"
#include <chrono>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include "../runtime/webrtc_audio.h"
#include "../runtime/fmod_audio.h"
#include "../runtime/log.h"
#include "../runtime/media.h"
#ifdef CORDIAL_NATIVE_GL
#include "gl_bridge.h"
#include "../runtime/pad_pointer.h"
#include "../runtime/menu_profile.h"
#include "../runtime/text_dialog.h"
#include <orbis/Pad.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include "egl_abi.h"
#endif
#include <cstdio>
#include <pthread.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#ifdef CORDIAL_ORBIS
extern "C" size_t cordial_native_heap_backed_bytes(void);
extern "C" void cordial_native_heap_guard_enable(void);
extern "C" void cordial_native_allocation_profile_begin(void);
extern "C" void cordial_native_allocation_profile_end(FILE*);
#endif
#include <jnivm.h>
#include <exception>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace {
FILE* jni_report;
JavaVM* owned_vm;
const JNIInvokeInterface* owned_invocation;
JNIInvokeInterface public_invocation;
JavaVM public_vm;
jint invoke_destroy(JavaVM*){return owned_invocation->DestroyJavaVM(owned_vm);}
jint invoke_attach(JavaVM*,JNIEnv** env,void* args){return owned_invocation->AttachCurrentThread(owned_vm,env,args);}
jint invoke_daemon(JavaVM*,JNIEnv** env,void* args){return owned_invocation->AttachCurrentThreadAsDaemon(owned_vm,env,args);}
jint invoke_detach(JavaVM*){return owned_invocation->DetachCurrentThread(owned_vm);}
jint invoke_getenv(JavaVM* supplied,void** env,jint version){
    const jint rc=owned_invocation->GetEnv(owned_vm,env,version);
    static std::atomic<unsigned> logged{0};
    if(rc!=JNI_OK || cordial::jni_call_trace::output || logged.fetch_add(1,std::memory_order_relaxed)<4)
        cordial::diagnostic_report(jni_report,"JNI GetEnv version=0x%x public_vm=%d reserved_owner=%d\n",version,supplied==&public_vm,supplied&&supplied->functions&&supplied->functions->reserved0!=nullptr);
    return rc;
}
JavaVM* invocation_vm(jnivm::VM* vm){
    owned_vm=vm->GetJavaVM();owned_invocation=owned_vm->functions;
    if(owned_invocation->reserved0!=vm)throw std::runtime_error("JNI owner missing before guest call");
    // Same owner-preserving invocation boundary as native/jni_shim.cpp.
    // Guest-created invocation-table copies need not preserve reserved fields.
    public_invocation=*owned_invocation;public_invocation.DestroyJavaVM=invoke_destroy;
    public_invocation.AttachCurrentThread=invoke_attach;public_invocation.AttachCurrentThreadAsDaemon=invoke_daemon;
    public_invocation.DetachCurrentThread=invoke_detach;public_invocation.GetEnv=invoke_getenv;
    public_vm.functions=&public_invocation;return &public_vm;
}
static bool verbose_probe_log=false;

// Only metadata at our JNI boundary: no arguments, object contents or engine
// state. Caller and native thread distinguish startup gaps from worker failures.
void jni_lookup(const char* kind,const char* name,const char* signature,bool found,void* caller,void* method=nullptr){
    if(found && !verbose_probe_log)return;
    const int saved=errno;int* guest=cordial_guest_errno();const int saved_guest=*guest;
    static std::atomic<unsigned> count{0};unsigned seq=count.fetch_add(1,std::memory_order_relaxed);
    if(seq<8192){
        char thread[33]{};
#ifdef CORDIAL_ORBIS
        int error=scePthreadGetname(scePthreadSelf(),thread);
#else
        int error=pthread_getname_np(pthread_self(),thread,sizeof(thread));
#endif
        cordial::diagnostic_report(jni_report,"JNI_LOOKUP seq=%u kind=%s name=%s signature=%s found=%d thread=%s caller=%p method=%p\n",
            seq,kind,name?name:"<null>",signature?signature:"-",found,error?"<unknown>":thread,caller,method);
    }else if(seq==8192)cordial::diagnostic_report(jni_report,"JNI_LOOKUP limit reached\n");
    *guest=saved_guest;errno=saved;
}
auto real_get_field=jnivm::VM::GetNativeInterfaceTemplate<true>().GetFieldID;
jfieldID traced_get_field(JNIEnv* env,jclass type,const char* name,const char* signature){
    auto value=real_get_field(env,type,name,signature);
    jni_lookup("field",name,signature,value!=nullptr,__builtin_return_address(0));
    if(!value)cordial::diagnostic_report(jni_report,"JNI missing instance field %s %s\n",name?name:"<null>",signature?signature:"<null>");return value;
}
auto real_get_method=jnivm::VM::GetNativeInterfaceTemplate<true>().GetMethodID;
jmethodID traced_get_method(JNIEnv* env,jclass type,const char* name,const char* signature){
    auto value=real_get_method(env,type,name,signature);
    jni_lookup("method",name,signature,value!=nullptr,__builtin_return_address(0),(void*)value);
    if(!value){
        auto cls=jnivm::JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(jnivm::ENV::FromJNIEnv(env),type);
        cordial::diagnostic_report(jni_report,"JNI missing instance method %s %s class=%s\n",name?name:"<null>",signature?signature:"<null>",cls?cls->getName().c_str():"<null>");
    }
    return value;
}
auto real_get_static_method=jnivm::VM::GetNativeInterfaceTemplate<true>().GetStaticMethodID;
jmethodID traced_get_static_method(JNIEnv* env,jclass type,const char* name,const char* signature){
    auto value=real_get_static_method(env,type,name,signature);
    jni_lookup("static_method",name,signature,value!=nullptr,__builtin_return_address(0),(void*)value);
    return value;
}
auto real_find_class=jnivm::VM::GetNativeInterfaceTemplate<true>().FindClass;
jclass traced_find_class(JNIEnv* env,const char* name){
    if(verbose_probe_log)cordial::diagnostic_report(jni_report,"BEGIN JNI FindClass %s\n",name?name:"<null>");
    jclass value=real_find_class(env,name);
    jni_lookup("class",name,nullptr,value!=nullptr,__builtin_return_address(0));
    if(verbose_probe_log || !value)cordial::diagnostic_report(jni_report,"END JNI FindClass %s: %s\n",name?name:"<null>",value?"found":"missing");
    return value;
}
}

#if defined(CORDIAL_ORBIS) && defined(CORDIAL_NETWORK_PROBE)
extern "C" int cordial_network_compare(void);
#endif
#ifdef CORDIAL_ORBIS
extern "C" int cordial_memory_read_probe(void);
#include "../runtime/raw_syscall_probe.h"
#include "../runtime/abi_bridge_client.h"
#endif
int main(int argc, char** argv) {
    FILE* out = stdout;
#ifdef CORDIAL_ORBIS
    out = std::fopen("/data/cordial-client-probe.log", "w");
    verbose_probe_log = (access("/data/cordial-verbose-probe", F_OK) == 0);
    cordial::install_crash_logger("/data/robdux-crash.log");
    if (!out) return 1;
    cordial::set_finalizer_trace(out);
    cordial_native_heap_guard_enable();
    if(FILE* marker=std::fopen("/app0/client-menu-profile","r")){
        std::fclose(marker);
        FILE* profile=std::fopen("/data/cordial-menu-profile.log","w");
        if(!profile){std::fprintf(out,"FAIL menu profile log errno=%d\n",errno);return 1;}
        cordial_menu_profile_start(profile);
        std::fprintf(out,"MENU_PROFILE runtime enabled\n");
    }
#endif
    std::setvbuf(out, nullptr, _IONBF, 0);
#if defined(CORDIAL_ORBIS) && defined(CORDIAL_NETWORK_PROBE)
    if(FILE* network_marker=std::fopen("/app0/client-network-probe","r")){
        std::fclose(network_marker);
        std::fprintf(out,"START standalone public network comparison\n");
        return cordial_network_compare();
    }
#endif
    std::string client_root;
    bool packaged_fallback=false;
    bool trace_startup=false;
#ifdef CORDIAL_ORBIS
    extern void robdux_boot_phase(const char*);
    extern void robdux_boot_finish();
    struct BootGuard {FILE* log; ~BootGuard(){cordial::abi_bridge::deactivate(log); robdux_boot_finish();}} boot_guard{out};
    auto marker_exists=[](const char* path){
        FILE* marker=std::fopen(path,"r");
        if(!marker)return false;
        std::fclose(marker);return true;
    };
    if(marker_exists("/app0/client-raw-syscall-probe"))
        cordial::raw_syscall_probe(out);
    if(marker_exists("/app0/client-memory-read-probe"))
        std::fprintf(out,"MEMORY_READ_PROBE result=%d\n",cordial_memory_read_probe());
    const bool boot_progress=marker_exists("/app0/client-startup-progress");
    cordial_gl_startup_progress(boot_progress,marker_exists("/app0/client-session-shader-cache"));
    const bool disk_shader_cache=marker_exists("/app0/client-disk-shader-cache");
    const bool disk_shader_ready=cordial_gl_disk_shader_cache(disk_shader_cache);
    std::fprintf(out,"SHADER_DISK_CACHE requested=%d ready=%d\n",disk_shader_cache,disk_shader_ready);
    CordialFrameMode game_frames=CORDIAL_FRAMES_STANDARD;
    FILE *weekend_screen=std::fopen("/app0/weekend/menu.gray","rb");
    std::fprintf(out,"START weekend menu present=%d\n",weekend_screen!=nullptr);
    if(weekend_screen){
        trace_startup=true;
        cordial::enable_looper_event_wakeup();
        std::fclose(weekend_screen);
        extern int robdux_weekend_menu(FILE *,bool,std::string&,CordialFrameMode&);
        FILE *log=fopen("/data/robdux-weekend.log","a");
        if(!log)return 1;
        setvbuf(log,nullptr,_IONBF,0);
        int choice=robdux_weekend_menu(log,boot_progress,client_root,game_frames);
        fprintf(log,"MENU client choice=%d\n",choice);
        fclose(log);
        if(choice<0)return 1;
        packaged_fallback=(choice==1)&&client_root=="/app0";
    }
    const int random_module=sceSysmoduleLoadModule(ORBIS_SYSMODULE_RANDOM);
    std::fprintf(out,"START libSceRandom load=0x%x\n",static_cast<unsigned>(random_module));
    if(random_module<0 && sceSysmoduleIsLoaded(ORBIS_SYSMODULE_RANDOM)!=0)return 1;
#endif
    try { if(client_root.empty())client_root=cordial::client_bundle_root(); }
    catch (const std::exception& error) {
        cordial::diagnostic_report(out,"FAIL client bundle: %s\n",error.what());return 1;
    }
    if (client_root != "/app0" && argc > 1) {
        cordial::diagnostic_report(out,"FAIL external client bundle conflicts with library argument\n");return 1;
    }
    cordial::diagnostic_report(out,"CLIENT bundle root=%s\n",client_root.c_str());
    cordial::boundary_trace_epoch=cordial::MonotonicClock::now();
    cordial::boundary_trace_log.store(out,std::memory_order_release);
    const auto client_library = client_root + "/libroblox.so";
    const auto client_content = client_root + "/assets/content";
    cordial::trace_large_mappings(out);
#ifdef CORDIAL_ORBIS
    if(marker_exists("/app0/client-socket-activity"))cordial_flow_start();
    if(marker_exists("/app0/client-resource-timeline"))cordial::timeline::start();
    if(marker_exists("/app0/client-cache-permission-probe"))
        cordial::asset_io::mutations.store(std::fopen("/data/cordial-cache-mutations.log","w"));
    if(marker_exists("/app0/client-asset-io-trace")){
        if(FILE* log=std::fopen("/data/cordial-asset-io.log","w")){
            std::fputs("ASSET_IO version=1 path_hash=fnv1a64\n",log);
            std::fflush(log);
            cordial::asset_io::output.store(log);
        }
    }
#endif
    if(FILE* marker=std::fopen("/app0/client-file-trace","r")){
        std::fclose(marker);cordial::file_trace_enabled.store(true);
        cordial::diagnostic_report(out,"DIAGNOSTIC file boundary trace enabled\n");
    }
    if(FILE* marker=std::fopen("/app0/client-tls-trace","r")){
        std::fclose(marker);cordial::tls_trace_enabled.store(true);
        cordial::diagnostic_report(out,"DIAGNOSTIC TLS metadata trace enabled\n");
    }
    if(FILE* profile=std::fopen((client_root+"/client-cordial-identity-diagnostic").c_str(),"r")){
        char version[49]={};unsigned ram=0;char mode[17]={};char extra=0;
        int count=std::fscanf(profile,"%48s %u %16s %c",version,&ram,mode,&extra);std::fclose(profile);
        bool android_mode=false;
        try{
            if(count==3){
                if(std::strcmp(mode,"android")==0)android_mode=true;
                else if(std::strcmp(mode,"windows")!=0)throw std::invalid_argument("identity mode");
            }else if(count!=2){
                throw std::invalid_argument("identity profile");
            }
            cordial::cordial_identity_diagnostic.configure(version,ram,android_mode);
        }
        catch(...){cordial::diagnostic_report(out,"FAIL Cordial identity diagnostic setup\n");return 1;}
        cordial::diagnostic_report(out,"DIAGNOSTIC Cordial %s parameter replay; engine=%s host_memory_mb=%u; not PS4 capabilities\n",
            android_mode?"android-tablet":"pc-windows-11",version,ram);
    }
    std::string android_api_diagnostic;
    if(FILE* api=std::fopen("/app0/client-android-api-diagnostic","r")){
        unsigned level=0;int read=std::fscanf(api,"%u",&level);std::fclose(api);
        if(read!=1 || (level!=26 && level!=33)){cordial::diagnostic_report(out,"FAIL Android API diagnostic setup\n");return 1;}
        android_api_diagnostic=std::to_string(level);
        cordial::diagnostic_report(out,"DIAGNOSTIC Android API parameter=%u; platform compatibility unverified\n",level);
    }
#ifdef CORDIAL_NATIVE_GL
    if(FILE* mode=std::fopen("/app0/client-gl-version-diagnostic","r")){
        int enabled=-1;int read=std::fscanf(mode,"%d",&enabled);std::fclose(mode);
        if(read!=1 || (enabled!=0 && enabled!=1)){cordial::diagnostic_report(out,"FAIL GL version diagnostic setup\n");return 1;}
        cordial_gl_version_diagnostic(enabled);
        cordial::diagnostic_report(out,"DIAGNOSTIC GL version query replay=%d without API tracing; no GLES3 conformance claim\n",enabled);
    }
    if(FILE* mode=std::fopen("/app0/client-gl-guarded-dispatch","r")){
        int enabled=-1;int read=std::fscanf(mode,"%d",&enabled);std::fclose(mode);
        if(read!=1 || (enabled!=0 && enabled!=1)){cordial::diagnostic_report(out,"FAIL GL guarded dispatch setup\n");return 1;}
        cordial_gl_guarded_dispatch(enabled);
        cordial::diagnostic_report(out,"ENABLED GL guarded dispatch=%d without API tracing\n",enabled);
    }
    if(FILE* mode=std::fopen("/app0/client-gl-integer-compatibility","r")){
        int enabled=-1;int read=std::fscanf(mode,"%d",&enabled);std::fclose(mode);
        if(read!=1 || (enabled!=0 && enabled!=1)){cordial::diagnostic_report(out,"FAIL GL integer compatibility setup\n");return 1;}
        cordial_gl_integer_compatibility(enabled);
        cordial::diagnostic_report(out,"ENABLED GL integer compatibility=%d without API tracing\n",enabled);
    }
    if(FILE* mode=std::fopen("/app0/client-gl-diagnostic","r")){
        cordial_egl_trace(1);
        int override_version=-1;int read=std::fscanf(mode,"%d",&override_version);std::fclose(mode);
        if(read!=1||cordial_gl_diagnostic(override_version)){cordial::diagnostic_report(out,"FAIL GL diagnostic setup\n");return 1;}
        cordial::diagnostic_report(out,"DIAGNOSTIC GL version_override=%d; no GLES3 or rendering acceptance\n",override_version);
    }
#endif
#ifdef CORDIAL_ORBIS
    if(FILE* direct=std::fopen("/app0/client-direct-memory","r")){
        std::fclose(direct);cordial::enable_direct_mappings(true);
        cordial::diagnostic_report(out,"ENABLED direct backing for large anonymous mappings\n");
    }
#endif
    const std::string activity_root=packaged_fallback?"/data/robdux-weekend-activity-v2":"/data/cordial-activity";
    cordial::shared_prefs::set_files_root(activity_root);
#ifdef CORDIAL_ORBIS
    if(marker_exists("/app0/client-disconnect-context")){
        cordial::disconnect_report=std::fopen("/data/cordial-disconnect-context.log","w");
        if(cordial::disconnect_report)cordial::recover_disconnect(activity_root+"/appData/logs",cordial::disconnect_report);
    }
#endif
    const std::string obb=activity_root+"/obb", external=activity_root+"/external";
    std::string cache=activity_root+"/cache";
#ifdef CORDIAL_ORBIS
    cordial::save_cache::root=activity_root;
    cordial::save_cache::report=out;
    if(marker_exists("/app0/client-save-cache")){
        if(cordial::save_cache::start(out,activity_root))cache=cordial::save_cache::mount+"/cache";
        else std::fprintf(out,"SAVE_CACHE fallback=activity-directory\n");
    }
    if(FILE* activity=std::fopen("/app0/client-activity","r")){
        std::fclose(activity);
        const int created=mkdir(activity_root.c_str(),0700);
        if(created<0 && errno!=EEXIST){cordial::diagnostic_report(out,"FAIL working directory creation\n");return 1;}
        if(!cordial::set_initial_guest_directory(activity_root.c_str())){cordial::diagnostic_report(out,"FAIL initial guest directory\n");return 1;}
        cordial::diagnostic_report(out,"PASS private writable guest working directory root=%s new=%d\n",activity_root.c_str(),created==0);
    }
#endif
    const char* path = argc > 1 ? argv[1] : client_library.c_str();
    linker::init();
    std::map<std::string,std::set<std::string>> providers;
    void* libdl=linker::dlopen("libdl.so",2);
    if(!libdl)return 1;
    for(const auto& symbol:cordial::dl_symbols()){
        if(linker::dlsym(libdl,symbol.first.c_str())!=symbol.second)return 1;
        providers[symbol.first].insert("libdl.so");
    }
    if(linker::dlclose(libdl))return 1;
    auto register_library=[&](const char* name,const cordial::Symbols& symbols){
        void* handle=linker::load_library(name,symbols);
        if(handle)for(const auto& symbol:symbols)providers[symbol.first].insert(name);
        return handle;
    };
    cordial::syslog_default_tag(argc?argv[0]:nullptr);
    auto libc=cordial::libc_symbols();
    auto syslogs=cordial::syslog_symbols();libc.insert(syslogs.begin(),syslogs.end());
    auto jumps=cordial::jump_symbols();libc.insert(jumps.begin(),jumps.end());
    auto signals=cordial::signal_symbols();libc.insert(signals.begin(),signals.end());
    auto stdio=cordial::stdio_symbols();libc.insert(stdio.begin(),stdio.end());
    register_library("libc.so",libc);
    register_library("libm.so", cordial::math_symbols());
    register_library("libandroid.so", cordial::android_symbols());
    register_library("liblog.so", cordial::log_symbols());
    auto media=cordial::media_format_symbols();auto codecs=cordial::codec_symbols();
    media.insert(codecs.begin(),codecs.end());
    register_library("libmediandk.so", media);
    // Match upstream EMPTY_LIBRARIES: OpenMAXAL contributes no static imports
    // in the inspected client. Keep the dependency discoverable, but expose no
    // media entry points and verify runtime feature lookup still fails.
    void* openmax = register_library("libOpenMAXAL.so", {});
    if (!openmax || linker::dlsym(openmax, "xaCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        cordial::diagnostic_report(out, "FAIL unsupported OpenMAXAL engine lookup contract\n");
        return 1;
    }
    cordial::diagnostic_report(out, "PASS OpenMAXAL dependency present; xaCreateEngine unavailable\n");
    // This inspected APK has no static OpenSL imports. Keep dynamic feature
    // discovery honest until there is a native audio backend.
    void* opensl = register_library("libOpenSLES.so", {});
    if (!opensl || linker::dlsym(opensl,"slCreateEngine") || !linker::dlerror() || linker::dlerror()) {
        cordial::diagnostic_report(out,"FAIL unsupported OpenSLES engine lookup contract\n");return 1;
    }
    cordial::diagnostic_report(out,"PASS OpenSLES dependency present; slCreateEngine unavailable\n");
#ifdef CORDIAL_NATIVE_GL
    if (cordial_egl_attach(out)) return 1;
    auto graphics = cordial::gl_symbols();
    void* gles = register_library("libGLESv2.so", graphics);
    if (!register_library("libEGL.so",cordial::egl_symbols())) return 1;
    cordial::diagnostic_report(out,"PASS bounded native EGL/native-window providers registered; client Surface not created\n");
    if (!gles || !linker::dlsym(gles,"glGetActiveUniform")) return 1;
    if (!linker::dlsym(gles,"glGenRenderbuffers") || !linker::dlsym(gles,"glGenerateMipmap") || linker::dlerror()) {
        cordial::diagnostic_report(out,"FAIL shared GLES renderbuffer lookup\n");return 1;
    }
    cordial::diagnostic_report(out,"PASS native GLES provider registered: %zu entries; renderbuffers registered\n",graphics.size());
#endif
#ifdef CORDIAL_ORBIS
    // Capture the registrations from this exact executable, not a source grep.
    // This is availability metadata, not evidence that an import can execute.
    FILE* inventory=std::fopen("/data/cordial-client-providers.tsv","w");
    if(!inventory)return 1;
    bool written=true;
    for(const auto& symbol:providers)for(const auto& library:symbol.second)
        if(cordial::diagnostic_report(inventory,"%s\t%s\n",symbol.first.c_str(),library.c_str())<0)written=false;
    if(std::fclose(inventory)||!written)return 1;
    cordial::diagnostic_report(out,"PASS provider inventory written: %zu distinct symbols\n",providers.size());
#endif
    cordial::diagnostic_report(out, "BEGIN client diagnostic; implemented libc/libm/Android/log/media/codec providers registered; H264 byte buffers only\n");
#ifdef CORDIAL_ORBIS
    robdux_boot_phase("LOADING CLIENT");
#endif
    void* guest = linker::dlopen(path, 2);
    if (guest) {
        void* entry=linker::dlsym(guest,"JNI_OnLoad");
        if(!entry){cordial::diagnostic_report(out,"FAIL client loaded without JNI_OnLoad: %s\n",linker::dlerror());return 1;}
        cordial::diagnostic_report(out,"PASS client relocation and constructors returned; JNI_OnLoad NOT called\n");
#ifdef CORDIAL_ORBIS
        cordial::set_crash_log_module(reinterpret_cast<uintptr_t>(linker::get_library_base(guest)));
        cordial::abi_bridge::register_maps(out, linker::get_library_base(guest), path);
#endif
#ifdef CORDIAL_ORBIS
        FILE* flag=std::fopen("/app0/client-jni-onload","r");
        if(flag){
            std::fclose(flag);jni_report=out;
            try {
                // Process lifetime: client worker threads may retain the VM.
                // ReturnNull=true prevents fabricated missing class objects.
                auto* vm=new jnivm::VM(true,true);
                vm->AddHook([](JNINativeInterface& table){table.FindClass=traced_find_class;table.GetMethodID=traced_get_method;table.GetFieldID=traced_get_field;table.GetStaticMethodID=traced_get_static_method;});
                if(FILE* trace=std::fopen("/app0/client-jni-call-trace","r")){
                    std::fclose(trace);cordial::jni_call_trace::output=out;
                    vm->AddHook([](JNINativeInterface& table){cordial::jni_call_trace::install(table);});
                    cordial::diagnostic_report(out,"DIAGNOSTIC JNI virtual/static invocation trace enabled; limit 20000 calls\n");
                }
                vm->initialize();
                auto properties=cordial::property_symbols();auto property=reinterpret_cast<int(*)(const char*,char*)>(properties.at("__system_property_get"));
                char model[92]={},manufacturer[92]={},device[92]={};
                property("ro.product.model",model);property("ro.product.manufacturer",manufacturer);property("ro.product.device",device);
                cordial::register_bootstrap_framework(vm->GetEnv().get(),{model,manufacturer,device,android_api_diagnostic});
                cordial::register_webrtc_audio(vm->GetEnv().get(),cordial::orbis_audio_output_api());
                cordial::register_fmod_audio(vm->GetEnv().get(),cordial::orbis_audio_output_api());
                cordial::SessionBoundary* session=nullptr;
                if(FILE* marker=std::fopen("/app0/client-session","r")){
                    std::fclose(marker);
                    if(mkdir("/data/cordial-session",0700)&&errno!=EEXIST){cordial::diagnostic_report(out,"FAIL session directory\n");return 1;}
                    session=new cordial::SessionBoundary(vm->GetEnv().get(),[&](const char* name){return linker::dlsym(guest,name);},"/data/cordial-session",out);
                }
                auto onload=reinterpret_cast<jint(*)(JavaVM*,void*)>(entry);
                JavaVM* exposed=invocation_vm(vm);
                JNIInvokeInterface copied=*exposed->functions;copied.reserved0=nullptr;
                JavaVM copied_vm;copied_vm.functions=&copied;void* checked_env=nullptr;
                if(copied_vm.GetEnv(&checked_env,JNI_VERSION_1_6)!=JNI_OK||checked_env!=vm->GetJNIEnv())throw std::runtime_error("JNI owner forwarding self-check failed");
                cordial::diagnostic_report(out,"PASS JNI invocation copy with cleared reserved owner delegates to owned VM\n");
                cordial::diagnostic_report(out,"BEGIN client JNI_OnLoad with strict bootstrap framework; Activity not created\n");
#ifdef CORDIAL_ORBIS
                robdux_boot_phase("STARTING ROBLOX");
#endif
                const jint version=onload(exposed,nullptr);
                cordial::diagnostic_report(out,"END client JNI_OnLoad version=0x%x pending_exception=%d\n",version,vm->GetJNIEnv()->ExceptionCheck());
                if((version!=JNI_VERSION_1_6&&version!=JNI_VERSION_1_4&&version!=JNI_VERSION_1_2)||vm->GetJNIEnv()->ExceptionCheck())return 1;
                cordial::diagnostic_report(out,"PASS client JNI_OnLoad returned; framework/gameplay unverified\n");
                FILE* activity_flag=std::fopen("/app0/client-activity","r");
                if(activity_flag){
                    std::fclose(activity_flag);
#ifndef CORDIAL_NATIVE_GL
                    cordial::diagnostic_report(out,"FAIL Activity requires native graphics backend\n");return 1;
#else
#ifdef CORDIAL_ORBIS
                    robdux_boot_phase("PREPARING ASSETS");
#endif
                    if(!cordial::android_configure(1280,720,"en","US")||!cordial::android_open_apk((client_root+"/assets.apk").c_str())){cordial::diagnostic_report(out,"FAIL Activity APK install\n");return 1;}
                    if(!cordial::ensure_activity_directory(out,"obb",obb.c_str()) ||
                       !cordial::ensure_activity_directory(out,"external",external.c_str()) ||
                       !cordial::ensure_activity_directory(out,"cache",cache.c_str()))return 1;
                    // A console package has no host runner to provision TLS roots.
                    // Replace atomically from the APK's immutable CA bundle.
                    if(cordial::asset_io::mutations.load()){
                        std::string probe_dir=cache+"/rbx-storage";
                        if(!mkdir(probe_dir.c_str(),0700) || errno==EEXIST)
                            cordial::cache_permission_probe(out,probe_dir,cordial::save_cache::contains(probe_dir)?0666:0600);
                    }
                    if(mkdir((activity_root+"/exe").c_str(),0700)&&errno!=EEXIST){cordial::diagnostic_report(out,"FAIL certificate directory\n");return 1;}
                    {
                        std::ifstream source(client_root+"/assets/ssl/cacert.pem",std::ios::binary);
                        std::ofstream target(activity_root+"/exe/cacert.pem.tmp",std::ios::binary|std::ios::trunc);
                        if(!source||!target){cordial::diagnostic_report(out,"FAIL opening CA bundle\n");return 1;}
                        target<<source.rdbuf();target.flush();
                        const bool copied=source.good()&&target.good();target.close();
                        if(!copied||target.fail()||std::rename((activity_root+"/exe/cacert.pem.tmp").c_str(),(activity_root+"/exe/cacert.pem").c_str())){
                            cordial::diagnostic_report(out,"FAIL installing CA bundle\n");return 1;
                        }
                        cordial::diagnostic_report(out,"PASS installed APK CA bundle\n");
                    }
                    std::array<void*,5> storage_exports{};
                    const char* storage_names[]={"nativeSetFilesDirectory","nativeSetCacheDirectory","nativeSetExternalDirectory","nativeSetBaseDataDirectories"};
                    for(int i=0;i<4;++i){auto symbol=std::string("Java_com_roblox_engine_jni_NativeSettingsInterface_")+storage_names[i];storage_exports[i]=linker::dlsym(guest,symbol.c_str());}
                    storage_exports[4]=linker::dlsym(guest,"Java_com_roblox_client_LocalStorageManager_initStorageManagerNativeV3");
                    // Pre-create Android private data layout and pass files/cache early (after
                    // exe/cacert.pem is installed) so RbxStorage::init has valid roots, matching
                    // Linux Cordial load.rs CORDIAL_EARLY_DIRS=files,cache.
                    for(const std::string& sub:{
                        activity_root+"/shared_prefs",
                        activity_root+"/rbx-storage",
                        activity_root+"/appData",
                        activity_root+"/appData/LocalStorage",
                        activity_root+"/appData/OTAPatchBackups",
                        activity_root+"/appData/rbx-storage",
                        activity_root+"/appData/ClientSettings",
                        cache+"/ContentProvider_2",
                        cache+"/rbx-storage",
                        cache+"/sounds",
                    }){
                        mode_t dir_mode=0700;
#ifdef CORDIAL_ORBIS
                        if(cordial::save_cache::contains(sub))dir_mode=0777;
#endif
                        if(mkdir(sub.c_str(),dir_mode)&&errno!=EEXIST){
                            cordial::diagnostic_report(out,"FAIL Activity sub-directory errno=%d\n",errno);return 1;
                        }
                    }
                    {
                        auto* e=vm->GetEnv()->GetJNIEnv();
                        vm->GetEnv()->GetClass("com/roblox/engine/jni/NativeSettingsInterface");
                        if(e->PushLocalFrame(8)==0){
                            auto scls=e->FindClass("com/roblox/engine/jni/NativeSettingsInterface");
                            auto fstr=e->NewStringUTF(activity_root.c_str());
                            auto cstr=e->NewStringUTF(cache.c_str());
                            if(scls&&fstr&&cstr){
                                if(storage_exports[0])reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(storage_exports[0])(e,scls,fstr);
                                if(!e->ExceptionCheck()&&storage_exports[1])reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(storage_exports[1])(e,scls,cstr);
                            }
                            bool bad=e->ExceptionCheck();
                            e->PopLocalFrame(nullptr);
                            if(bad){cordial::diagnostic_report(out,"FAIL early files/cache directories exception\n");return 1;}
                            cordial::diagnostic_report(out,"PASS early files/cache directories configured\n");
                        }
                    }
                    // Process lifetime: initializeNativeCode may retain references
                    // and start workers even when it never returns a handle.
                    cordial::ClientBootstrap* bootstrap=nullptr;
                    std::ifstream settings_file(client_root+"/client-settings.json");
                    if(settings_file){
                        auto read=[](std::istream& file){std::ostringstream buffer;buffer<<file.rdbuf();return buffer.str();};
                        auto settings=read(settings_file);std::ifstream names_file(client_root+"/native-flag-names.txt");auto names=read(names_file);
                        void* settings_fn=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativeInitClientSettings");
                        void* flags_fn=linker::dlsym(guest,"Java_com_roblox_client_flags_FlagJniInterface_nativeInitializeNativeFlags");
                        bootstrap=new cordial::ClientBootstrap(vm,settings_fn,flags_fn,std::move(settings),std::move(names),out);
                    }
#ifdef CORDIAL_ORBIS
                    robdux_boot_phase("PREPARING GRAPHICS");
                    robdux_boot_finish();
#endif
                    auto* activity=new cordial::ActivityBoundary(vm->GetEnv().get(),cordial_egl_native_window(),[out,bootstrap]{
                        if(bootstrap)return bootstrap->run();
                        cordial::diagnostic_report(out,"FAIL Activity bootstrap: launch flags/InitParams not ported\n");return false;
                    },"en","US",android_api_diagnostic.c_str());
                    if(trace_startup){
                        cordial::surface_trace_phase.store(1);
                        cordial::surface_trace_log.store(out,std::memory_order_release);
                    }
                    activity->set_trace([out,trace_startup](const char* method,bool begin){
                        if(trace_startup){
                            const char* const stages[]={"nativePostClientSettingsLoadedInitialization3","nativeGameGlobalInit",
                                "nativeUpdateAdapterInit","nativeAppBridgeV2InitWithParams","nativeAppBridgeStartLuaAppDM"};
                            for(unsigned i=0;i<5;++i)if(!std::strcmp(method,stages[i])){
                                if(i==3)cordial::report_player_start(out,begin?"before-bridge-init":"after-bridge-init");
                                if(i==4)cordial::report_player_start(out,begin?"before-lua":"after-lua");
                                if(begin){
                                    cordial::app_start_step.store(i+1);
                                    cordial::app_start_sequence.store(0);
                                    cordial::app_start_log.store(out,std::memory_order_release);
                                }else if(i==4)cordial::app_start_log.store(nullptr,std::memory_order_release);
                                break;
                            }
                        }
                        if(trace_startup && std::strcmp(method,"onSurfaceCreatedNative")==0){
                            if(begin)cordial::surface_trace_phase.store(2);
                            else cordial::surface_trace_log.store(nullptr,std::memory_order_release);
                        }
                        cordial::diagnostic_report(out,"%s client Activity callback %s\n",begin?"BEGIN":"END",method);
                    });
                    auto init=linker::dlsym(guest,"Java_com_google_androidgamesdk_GameActivity_initializeNativeCode");
                    auto loopers=cordial::looper_symbols();
                    auto prepare=reinterpret_cast<void*(*)(int)>(loopers.at("ALooper_prepare"));
                    auto current=reinterpret_cast<void*(*)()>(loopers.at("ALooper_forThread"));
                    void* main_looper=prepare(0);
                    auto *thread_looper=current();
                    if(!main_looper||thread_looper!=main_looper){cordial::diagnostic_report(out,"FAIL Activity main-thread looper prepare created=%d current_matches=%d guest_errno=%d\n",main_looper!=nullptr,thread_looper==main_looper,*cordial_guest_errno());return 1;}
                    cordial::diagnostic_report(out,"PASS Activity main-thread looper prepared\n");
                    cordial::diagnostic_report(out,"BEGIN client Activity initializeNativeCode\n");
                    if(!activity->initialize(init,activity_root.c_str(),obb.c_str(),external.c_str())){
                        cordial::diagnostic_report(out,"FAIL client Activity initialize: %s\n",activity->error());return 1;
                    }
                    cordial::diagnostic_report(out,"END client Activity initializeNativeCode handle=%lld\n",(long long)activity->handle());
                    if(!activity->attach_input()){cordial::diagnostic_report(out,"FAIL client Activity input attachment: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"PASS client Activity input connection attached\n");
                    auto asset_init=linker::dlsym(guest,"Java_com_roblox_client_JNIAAssetManagerSetup_initNative");
                    cordial::diagnostic_report(out,"BEGIN client engine asset-manager initialization\n");
                    if(!activity->initialize_assets(asset_init)){cordial::diagnostic_report(out,"FAIL client engine assets: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"END client engine asset-manager initialization; resource reads unverified\n");
                    if(!activity->configure_storage(storage_exports,activity_root.c_str(),cache.c_str(),external.c_str())){cordial::diagnostic_report(out,"FAIL client storage: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"BEGIN client engine InitParams\n");
                    auto set_params=linker::dlsym(guest,"Java_com_roblox_client_startup_MainGameActivity_nativeAppBridgeSetInitParams");
                    if(!activity->set_app_params(set_params,client_content.c_str())){cordial::diagnostic_report(out,"FAIL client InitParams: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"END client engine InitParams\n");
                    if(!activity->start()){cordial::diagnostic_report(out,"FAIL client Activity lifecycle: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"PASS client Activity lifecycle and Surface delivered; rendering unverified\n");
                    // Wait for bootstrapTheApp settings+flags delivery (matching load.rs
                    // wait_for_settings_delivery) before calling policy/version/channel/webview/cookie
                    // natives, which initialize the TaskScheduler and crash if flags are still loading.
                    if(bootstrap){
                        const auto wait_deadline=cordial::MonotonicClock::now()+std::chrono::seconds(5);
                        while(!bootstrap->status().complete && cordial::MonotonicClock::now()<wait_deadline)
                            std::this_thread::sleep_for(std::chrono::milliseconds(2));
                        if(!bootstrap->status().complete){
                            cordial::diagnostic_report(out,"FAIL bootstrap flags not complete before policy setup\n");return 1;
                        }
                    }
                    {
                        auto* env_wrap=vm->GetEnv().get();
                        auto* e=env_wrap->GetJNIEnv();
                        env_wrap->GetClass("com/roblox/client/startup/MainGameActivity");
                        env_wrap->GetClass("com/roblox/engine/jni/NativeSettingsInterface");
                        env_wrap->GetClass("com/roblox/engine/jni/NativeGLInterface");
                        auto call_static_1=[&](const char* sym,const char* cls_name,const std::string& arg)->bool{
                            void* fn=linker::dlsym(guest,sym);
                            if(!fn)return true;
                            if(e->PushLocalFrame(8)<0)return false;
                            jclass cls=e->FindClass(cls_name);
                            jstring s=e->NewStringUTF(arg.c_str());
                            bool ok=cls&&s&&!e->ExceptionCheck();
                            if(ok){
                                reinterpret_cast<void(*)(JNIEnv*,jclass,jstring)>(fn)(e,cls,s);
                                ok=!e->ExceptionCheck();
                            }
                            e->PopLocalFrame(nullptr);
                            return ok;
                        };
                        const std::string prefs_file=activity_root+"/appData/GlobalBasicSettings_13.xml";
                        if(!call_static_1("Java_com_roblox_client_startup_MainGameActivity_nativeSetAssetPath","com/roblox/client/startup/MainGameActivity",client_content) ||
                           !call_static_1("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetDefaultAppPolicyFile","com/roblox/engine/jni/NativeSettingsInterface","content/guac/defaultConfigs/GuacDefaultPolicy-GlobalDist.json") ||
                           !call_static_1("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetPreferencesFile","com/roblox/engine/jni/NativeSettingsInterface",prefs_file) ||
                           (cordial::cordial_identity_diagnostic.enabled && !call_static_1("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetRobloxVersion","com/roblox/engine/jni/NativeSettingsInterface",cordial::cordial_identity_diagnostic.engine_version)) ||
                           !call_static_1("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeOverrideChannelPlatformName","com/roblox/engine/jni/NativeSettingsInterface","GoogleAndroidApp") ||
                           !call_static_1("Java_com_roblox_engine_jni_NativeSettingsInterface_nativeSetRobloxChannel","com/roblox/engine/jni/NativeSettingsInterface","production") ||
                           (cordial::cordial_identity_diagnostic.enabled && !call_static_1("Java_com_roblox_engine_jni_NativeGLInterface_setWebviewUserAgent","com/roblox/engine/jni/NativeGLInterface",cordial::cordial_identity_diagnostic.user_agent(1280,720)))){
                            cordial::diagnostic_report(out,"FAIL client policy/version/channel setup\n");return 1;
                        }
                        if(session){
                            if(void* cookie_hook=linker::dlsym(guest,"Java_com_roblox_universalapp_cookie_JNICookieProtocol_updateOnSetCookieHandler")){
                                if(session->register_cookie_handler(cookie_hook))
                                    cordial::diagnostic_report(out,"SESSION OnSetCookieHandler registered\n");
                            }
                        }
                        env_wrap->GetClass("com/roblox/universalapp/activitylifecyclecallbacks/JNIActivityLifecycleCallbacks");
                        unsigned lifecycle_fired=0;
                        const char* lifecycle_stages[]={
                            "nativeOnPreCreated","nativeOnCreated","nativeOnPostCreated",
                            "nativeOnPreStarted","nativeOnStarted","nativeOnPostStarted",
                            "nativeOnPreResumed","nativeOnResumed","nativeOnPostResumed"};
                        for(const char* stage:lifecycle_stages){
                            std::string sym=std::string("Java_com_roblox_universalapp_activitylifecyclecallbacks_JNIActivityLifecycleCallbacks_")+stage;
                            if(!call_static_1(sym.c_str(),"com/roblox/universalapp/activitylifecyclecallbacks/JNIActivityLifecycleCallbacks","com.roblox.client.ActivityNativeMain")){
                                cordial::diagnostic_report(out,"FAIL client JNIActivityLifecycleCallbacks %s\n",stage);return 1;
                            }
                            if(linker::dlsym(guest,sym.c_str()))++lifecycle_fired;
                        }
                        cordial::diagnostic_report(out,"PASS client policy/version/channel configured lifecycle=%u/9\n",lifecycle_fired);
                    }
                    std::array<void*,6> app_exports{};
                    const char* app_names[]={"nativePostClientSettingsLoadedInitialization3","nativeGameGlobalInit","nativeUpdateAdapterInit","nativeAppBridgeV2InitWithParams","nativeAppBridgeStartLuaAppDM","setTaskSchedulerBackgroundMode"};
                    for(int i=0;i<6;++i){auto symbol=std::string("Java_com_roblox_engine_jni_NativeGLInterface_")+app_names[i];app_exports[i]=linker::dlsym(guest,symbol.c_str());}
                    if(cordial_egl_release_owner()){cordial::diagnostic_report(out,"FAIL native graphics bootstrap ownership release\n");return 1;}
                    cordial::diagnostic_report(out,"PASS native graphics released for engine render thread\n");
                    if(!activity->prepare_app(app_exports,[&]{return !session||session->restore();})){cordial::diagnostic_report(out,"FAIL client AppBridge preparation: %s\n",activity->error());return 1;}
                    cordial::WebBridge* web=nullptr;
                    if(FILE* marker=std::fopen("/app0/client-webbridge","r")){
                        std::fclose(marker);web=new cordial::WebBridge(vm->GetEnv().get());
                        if(!web->arm([&](const char* symbol){return linker::dlsym(guest,symbol);},"/data/cordial-web")){cordial::diagnostic_report(out,"FAIL %s\n",web->error());return 1;}
                        cordial::diagnostic_report(out,"WEB protocol initialized and subscriptions connected; Firefox transport enabled\n");
                    }
                    cordial::diagnostic_report(out,"BEGIN client engine AppBridge start\n");
                    auto start_app=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativeAppBridgeV2StartAppWithParams");
                    auto update_surface_app=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativeAppBridgeV2UpdateSurfaceAppWithPlatformParams");
                    auto update_surface_game=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativeAppBridgeV2UpdateSurfaceGameWithPlatformParams");
                    {
                        cordial::AppStartObserver observer(out,packaged_fallback);
                        if(!activity->start_app(start_app)){cordial::diagnostic_report(out,"FAIL client AppBridge: %s\n",activity->error());return 1;}
                        if(!activity->update_surfaces(update_surface_app,update_surface_game)){cordial::diagnostic_report(out,"FAIL client AppBridge surface update: %s\n",activity->error());return 1;}
                    }
                    cordial::diagnostic_report(out,"END client engine AppBridge start; surfaces updated app=%d game=%d; rendering unverified\n",update_surface_app!=nullptr,update_surface_game!=nullptr);
                    auto poll=reinterpret_cast<int(*)(int,int*,int*,void**)>(loopers.at("ALooper_pollOnce"));
                    const unsigned before=cordial_egl_presentations();
                    unsigned observation_seconds=5;
                    if(FILE* duration=std::fopen("/app0/client-observation-seconds","r")){
                        int read=std::fscanf(duration,"%u",&observation_seconds);std::fclose(duration);
                        if(read!=1 || observation_seconds>900){cordial::diagnostic_report(out,"FAIL invalid observation duration\n");return 1;}
                    }
                    bool pad_enabled=false,scripted_click=false,scripted_text=false,control_enabled=false;
                    if(FILE* marker=std::fopen("/app0/client-control","r")){control_enabled=true;std::fclose(marker);}
                    if(FILE* marker=std::fopen("/app0/client-text-dialog-test","r")){scripted_text=true;std::fclose(marker);sceUserServiceInitialize(nullptr);}
                    if(FILE* marker=std::fopen("/app0/client-pad","r")){pad_enabled=true;std::fclose(marker);}
                    if(FILE* marker=std::fopen("/app0/client-input-click-test","r")){scripted_click=true;std::fclose(marker);}
                    std::array<void*,3> input_exports{};
                    void* wheel_export=nullptr;
                    const bool direct_pad=pad_enabled && marker_exists("/app0/client-direct-pad");
                    cordial::GamepadExports gamepad_api;
                    if(direct_pad){
                        gamepad_api={
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeGamepadConnectEventWithGamepadType"),
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeGamepadDisconnectEvent"),
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeGamepadButtonEvent"),
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeGamepadAxisEvent"),
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeSetGamepadSupportedKeyWithGamepadType"),
                            linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativeSetGamepadSupportedMotionWithGamepadType")
                        };
                        cordial::diagnostic_report(out,"INPUT native gamepad available=%d\n",int(gamepad_api.complete()));
                    }
                    int pad_handle=-1;
                    if(pad_enabled||scripted_click||control_enabled){
                        const char* names[]={"Java_com_roblox_engine_jni_NativeInputInterface_nativePassMouseMove","Java_com_roblox_engine_jni_NativeInputInterface_nativePassMouseButton","Java_com_roblox_engine_jni_NativeGLInterface_nativePassKeyEvent"};
                        for(int i=0;i<3;++i){input_exports[i]=linker::dlsym(guest,names[i]);if(!input_exports[i]){cordial::diagnostic_report(out,"FAIL missing input export %s\n",names[i]);return 1;}}
                        wheel_export=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeInputInterface_nativePassMouseWheel");
                        if(!wheel_export)cordial::diagnostic_report(out,"INPUT wheel unavailable: missing nativePassMouseWheel\n");
                        if(pad_enabled){
                            sceUserServiceInitialize(nullptr);int user=-1;
                            int init=scePadInit(),usr=sceUserServiceGetInitialUser(&user);
                            if(init<0||usr<0||(pad_handle=scePadOpen(user,0,0,nullptr))<0){cordial::diagnostic_report(out,"FAIL pad setup init=%d user=%d handle=%d\n",init,usr,pad_handle);return 1;}
                            cordial::diagnostic_report(out,"INPUT pad opened direct=%d; dpad=pointer cross=click circle=back\n",direct_pad);
                        }
                    }
                    bool text_roundtrip=false;
                    if(FILE* marker=std::fopen("/app0/client-text-roundtrip-test","r")){text_roundtrip=true;std::fclose(marker);}
                    unsigned text_test_phase=0;auto text_test_time=cordial::MonotonicClock::now();
                    cordial::TextDialog text_dialog;
                    void* text_sync=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_syncTextboxTextAndCursorPosition2");
                    void* text_return=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativeReturnPressedFromOnScreenKeyboard");
                    void* text_finish=linker::dlsym(guest,"Java_com_roblox_engine_jni_NativeGLInterface_nativePassText");
                    // The opening mouse press belongs to the editor until IME closes.
                    // A synthetic release while it owns focus can blur border/padding clicks.
                    bool pointer_rearmed=true,dialog_sustained=false;
                    auto dialog_open_since=cordial::MonotonicClock::time_point{};
                    cordial::PadPointer pointer;unsigned input_events=0,test_phase=0;bool pointer_sent=false;int pad_status=-999;uint32_t previous_buttons=0;unsigned previous_axes=0x8080;
                    auto previous_input=cordial::MonotonicClock::now(),test_pressed=previous_input;
                    const auto deadline=cordial::MonotonicClock::now()+std::chrono::seconds(observation_seconds);
                    bool diagnostic_key_keepalive=false,control_pointer_known=false;float control_pointer_x=0,control_pointer_y=0;
                    cordial::GameplayPad gameplay;
                    cordial::PadNavigation navigation(gamepad_api.complete());
                    cordial::NativeGamepad gamepad;
                    unsigned active_axes=0;
                    auto send_gamepad=[&](const cordial::GamepadEvent& event){
                        using E=cordial::GamepadEvent;
                        if(!activity->gamepad_input(gamepad_api,event)){
                            cordial::diagnostic_report(out,"FAIL gamepad input: %s\n",activity->error());return false;
                        }
                        if(event.kind==E::Connect||event.kind==E::Disconnect)
                            cordial::diagnostic_report(out,"INPUT native connected=%d\n",int(event.kind==E::Connect));
                        if(event.kind==E::Button)
                            cordial::diagnostic_report(out,"INPUT native button=%d down=%d\n",event.code,event.value);
                        if(event.kind==E::Axis){
                            const unsigned bit=1u<<event.code;
                            const bool moving=(event.code==15||event.code==16)?event.z!=0:
                                event.x!=0||event.y!=0||event.z!=0;
                            if(bool(active_axes&bit)!=moving){
                                active_axes^=bit;
                                cordial::diagnostic_report(out,"INPUT native axis=%d active=%d monotonic_us=%llu\n",
                                    event.code,int(moving),(unsigned long long)cordial_menu_profile_clock());
                            }
                        }
                        ++input_events;return true;
                    };
                    bool looking=false;
                    auto send_pad_key=[&](bool down,int code){
                        if(!activity->key_input(input_exports[2],down,code))return false;
                        cordial::diagnostic_report(out,"INPUT gameplay key=%d down=%d\n",code,down);
                        ++input_events;return true;
                    };
                    auto stop_gameplay=[&]{
                        if(gamepad.connected())pointer_sent=false;
                        if(!gamepad.disconnect(send_gamepad))return false;
                        if(!gameplay.keys(0,128,128,send_pad_key))return false;
                        if(looking && !activity->pointer_input(input_exports,pointer.x,pointer.y,0,0,false,-1,-1,0))return false;
                        looking=false;return true;
                    };
                    unsigned key_keepalive_events=0;
                    int diagnostic_key=0;auto key_release_time=cordial::MonotonicClock::time_point{};
                    auto release_diagnostic_key=[&]{
                        if(!diagnostic_key)return true;
                        if(!activity->key_input(input_exports[2],false,diagnostic_key))return false;
                        cordial::diagnostic_report(out,"CONTROL key code=%d down=0 keepalive_events=%u\n",diagnostic_key,key_keepalive_events);diagnostic_key=0;++input_events;
                        FILE* result=std::fopen("/data/cordial-key-result.tmp","w");if(!result)return false;
                        std::fputs("released\n",result);std::fclose(result);
                        return std::rename("/data/cordial-key-result.tmp","/data/cordial-key-result")==0;
                    };
                    unsigned web_deliveries=0,experience_started=0,game_loaded=0;
                    bool experience_active=false;
                    // A PS4 join can take longer than the eight-second post-load window.
                    // The separate control harness keeps its opt-in 120-second comparison.
                    cordial::GameInputSeed game_seed(direct_pad?8000:120000,direct_pad?30000:120000);
                    bool game_seed_enabled=false;unsigned game_seed_events=0;
                    auto session_tick=cordial::MonotonicClock::now();bool session_saved=false;
                    auto looper_report=cordial::MonotonicClock::now();
#ifdef CORDIAL_ORBIS
                    cordial_native_allocation_profile_begin();
#endif
                    unsigned polls=0;auto heartbeat=cordial::MonotonicClock::now()+std::chrono::seconds(1);
                    cordial::diagnostic_report(out,"BEGIN client main looper observation presentations=%u duration_ms=%u\n",before,observation_seconds*1000);
                    // Zero explicitly selects an interactive run without a deadline.
                    while(observation_seconds==0 || cordial::MonotonicClock::now()<deadline){
                        if(poll(pad_enabled||scripted_click||control_enabled?16:50,nullptr,nullptr,nullptr)==-4){cordial::diagnostic_report(out,"FAIL client main looper poll\n");return 1;}
                        if(session&&(session->take_dirty()||cordial::MonotonicClock::now()>=session_tick)){
                            bool saved=session->save();if(!saved||!session_saved)cordial::diagnostic_report(out,"SESSION snapshot %s (contents withheld)\n",saved?"saved":"failed");
                            session_saved=saved;session_tick=cordial::MonotonicClock::now()+std::chrono::seconds(saved?15:2);
                        }
                        if(control_enabled){
                            if(FILE* command=std::fopen("/data/cordial-game-seed-command","r")){
                                int enabled=-1;char extra=0;int fields=std::fscanf(command,"%d %c",&enabled,&extra);std::fclose(command);
                                if(fields!=1||(enabled!=0&&enabled!=1)){cordial::diagnostic_report(out,"FAIL invalid game seed command\n");return 1;}
                                game_seed_enabled=enabled;std::remove("/data/cordial-game-seed-command");
                                cordial::diagnostic_report(out,"CONTROL game seed enabled=%d\n",enabled);
                            }
                            if(diagnostic_key&&cordial::MonotonicClock::now()>=key_release_time&&!release_diagnostic_key()){cordial::diagnostic_report(out,"FAIL key release\n");return 1;}
                            if(FILE* command=std::fopen("/data/cordial-key-command","r")){
                                int code=0,hold=0,keepalive=0;char extra=0;int fields=std::fscanf(command,"%d %d %d %c",&code,&hold,&keepalive,&extra);
                                std::fclose(command);std::remove("/data/cordial-key-command");
                                if(fields!=3||(keepalive!=0&&keepalive!=1)||diagnostic_key||(code!=17&&code!=30&&code!=31&&code!=32&&code!=57&&code!=1)||hold<50||hold>2000||activity->textbox_snapshot().requested){cordial::diagnostic_report(out,"FAIL invalid diagnostic key command/state\n");return 1;}
                                if(!activity->key_input(input_exports[2],true,code)){cordial::diagnostic_report(out,"FAIL key press\n");return 1;}
                                diagnostic_key=code;diagnostic_key_keepalive=keepalive;key_keepalive_events=0;key_release_time=cordial::MonotonicClock::now()+std::chrono::milliseconds(hold);++input_events;
                                cordial::diagnostic_report(out,"CONTROL key code=%d down=1 hold_ms=%d keepalive=%d\n",code,hold,keepalive);
                            }
                            if(FILE* command=std::fopen("/data/cordial-pointer-command","r")){
                                int x=0,y=0,button=0;char extra=0;
                                int fields=std::fscanf(command,"%d %d %d %c",&x,&y,&button,&extra);
                                std::fclose(command);std::remove("/data/cordial-pointer-command");
                                if(fields!=3||x<0||x>=1280||y<0||y>=720||button< -1||button>1){cordial::diagnostic_report(out,"FAIL invalid diagnostic pointer command\n");return 1;}
                                // Match input.rs::mouse_delta: an absolute pointer command
                                // carries real motion after its first known position.
                                const float dx=control_pointer_known?x-control_pointer_x:0;
                                const float dy=control_pointer_known?y-control_pointer_y:0;
                                if(!activity->pointer_input(input_exports,x,y,dx,dy,true,button,-1)){cordial::diagnostic_report(out,"FAIL diagnostic pointer dispatch\n");return 1;}
                                control_pointer_known=true;control_pointer_x=x;control_pointer_y=y;
                                ++input_events;
                                cordial::diagnostic_report(out,"CONTROL pointer x=%d y=%d button=%d dx=%.1f dy=%.1f\n",x,y,button,dx,dy);
                            }
                            if(FILE* command=std::fopen("/data/cordial-wheel-command","r")){
                                int x=0,y=0,steps=0;char extra=0;int fields=std::fscanf(command,"%d %d %d %c",&x,&y,&steps,&extra);
                                std::fclose(command);std::remove("/data/cordial-wheel-command");
                                if(fields!=3||x<0||x>=1280||y<0||y>=720||steps< -20||steps>20){cordial::diagnostic_report(out,"FAIL invalid diagnostic wheel command\n");return 1;}
                                if(!activity->wheel_input(wheel_export,x,y,steps)){
                                    cordial::diagnostic_report(out,"FAIL wheel dispatch: %s\n",activity->error());return 1;
                                }
                                ++input_events;cordial::diagnostic_report(out,"CONTROL wheel x=%d y=%d steps=%d\n",x,y,steps);
                            }
                        }
                        // Match Linux Cordial idle_keepalive only during a held key.
                        // Reuse the real pointer position; never invent a mouse move.
                        if(diagnostic_key&&diagnostic_key_keepalive&&control_pointer_known){
                            if(!activity->pointer_input(input_exports,control_pointer_x,control_pointer_y,0,0,true,-1,-1)){cordial::diagnostic_report(out,"FAIL key keepalive\n");return 1;}
                            ++key_keepalive_events;
                        }
                        const bool was_editing=text_dialog.active();
                        if((pad_enabled||scripted_text)&&!text_dialog.tick(*activity,text_sync,text_finish,out,pointer_rearmed,text_return))return 1;
                        if(was_editing&&!text_dialog.active())pointer_rearmed=false;
                        if(text_dialog.active()){
                            if(!was_editing){
                                if(!stop_gameplay())return 1;
                                navigation.update(false,0,128,0);
                                dialog_open_since=cordial::MonotonicClock::now();
                            }
                            if(cordial::MonotonicClock::now()-dialog_open_since>=std::chrono::seconds(2))dialog_sustained=true;
                        }
                        if(text_roundtrip){
                            auto now=cordial::MonotonicClock::now();
                            auto click_field=[&](float y){return activity->pointer_input(input_exports,640,y,0,0,true,1,-1)&&activity->pointer_input(input_exports,640,y,0,0,false,0,-1);};
                            if(text_test_phase==0&&text_dialog.active()){
                                text_dialog.dismiss();auto focus=activity->textbox_snapshot();
                                if(!activity->finish_text(text_sync,text_finish,focus.handle,u"CordialTest42")){cordial::diagnostic_report(out,"FAIL synthetic text completion\n");return 1;}
                                text_test_phase=1;text_test_time=now;
                            }else if(text_test_phase==1&&now-text_test_time>std::chrono::seconds(2)){
                                if(!click_field(395))return 1;text_test_phase=2;
                            }else if(text_test_phase==2&&text_dialog.active()){
                                if(!activity->textbox_snapshot().password){cordial::diagnostic_report(out,"FAIL expected password focus\n");return 1;}
                                text_dialog.dismiss();text_test_phase=3;text_test_time=now;
                            }else if(text_test_phase==3&&now-text_test_time>std::chrono::seconds(2)){
                                if(!click_field(323))return 1;text_test_phase=4;
                            }else if(text_test_phase==4&&text_dialog.active()){
                                auto focus=activity->textbox_snapshot();
                                if(focus.password||focus.text!="CordialTest42"){cordial::diagnostic_report(out,"FAIL text roundtrip bytes=%zu\n",focus.text.size());return 1;}
                                cordial::diagnostic_report(out,"PASS synthetic text roundtrip: engine refocus returned dummy text; password dialog opened\n");text_test_phase=5;
                            }
                        }
                        const auto notifications=activity->helper_snapshot();
                        bool pad_hover_idle=false;
                        // Home also reports onGameLoaded. Only the experience lifecycle owns the sticks.
                        if(notifications.experience_started!=experience_started||notifications.experience_active!=experience_active){
                            if(!stop_gameplay())return 1;
                            experience_active=notifications.experience_active;
                            if(game_frames!=CORDIAL_FRAMES_STANDARD)
                                cordial_gl_game_frames(experience_active?game_frames:CORDIAL_FRAMES_STANDARD);
                            navigation.experience(notifications.experience_started,direct_pad&&experience_active);
                            if(direct_pad)game_seed_enabled=experience_active&&!marker_exists("/data/cordial-no-game-seed");
                            cordial::diagnostic_report(out,"INPUT experience active=%d gameplay=%d native=%d\n",
                                int(experience_active),int(navigation.playing()),int(navigation.using_gamepad()));
                        }
                        if((pad_enabled||scripted_click)&&!text_dialog.active()){
                            const auto now=cordial::MonotonicClock::now();float dt=std::chrono::duration<float>(now-previous_input).count();previous_input=now;
                            OrbisPadData data{};int result=0;
                            if(pad_enabled){
                                result=scePadReadState(pad_handle,&data);
                                int status=result<0?result:int(data.connected);
                                unsigned axes=(unsigned(data.leftStick.x)<<8)|data.leftStick.y;
                                if(result>=0&&data.connected&&(data.buttons!=previous_buttons||axes!=previous_axes)){
                                    if(verbose_probe_log)cordial::diagnostic_report(out,"INPUT raw buttons=0x%x left=%u,%u\n",data.buttons,unsigned(data.leftStick.x),unsigned(data.leftStick.y));
                                    previous_buttons=data.buttons;previous_axes=axes;
                                }
                                if(status!=pad_status){cordial::diagnostic_report(out,"INPUT pad status read=%d connected=%u\n",result,unsigned(data.connected));pad_status=status;}
                            }
                            else {data.connected=1;data.leftStick.x=data.leftStick.y=128;
                                if(test_phase==0&&cordial_egl_presentations()>=4){test_phase=1;test_pressed=now;}
                                if(test_phase==1&&now-test_pressed>std::chrono::milliseconds(150))test_phase=2;
                                if(scripted_text&&test_phase==2&&now-test_pressed>std::chrono::seconds(4)){
                                    test_phase=3;test_pressed=now;pointer.x=670;pointer.y=312;
                                    if(!activity->pointer_input(input_exports,670,312,30,-85,true,-1,-1))return 1;
                                }
                                if(test_phase==3&&now-test_pressed>std::chrono::milliseconds(1000))test_phase=4;
                                data.buttons=(test_phase==1||test_phase==3)?0x4000:0;
                            }
                            if(!pointer_rearmed){
                                if(result>=0&&data.connected&&!data.buttons)pointer_rearmed=true;
                                data.buttons=0;data.leftStick.x=data.leftStick.y=128;
                                data.rightStick.x=data.rightStick.y=128;
                            }
                            const bool active=pad_enabled&&result>=0&&data.connected&&pointer_rearmed;
                            const bool was_cursor=navigation.cursor,was_native=navigation.native;
                            const int wheel=navigation.update(active,data.buttons,data.rightStick.y,dt);
                            if(was_native!=navigation.native||was_cursor!=navigation.cursor){
                                if(!stop_gameplay())return 1;
                                if(!navigation.using_gamepad())pointer_sent=false;
                            }
                            if(was_native!=navigation.native)
                                cordial::diagnostic_report(out,"INPUT native selected=%d\n",int(navigation.native));
                            if(was_cursor!=navigation.cursor)
                                cordial::diagnostic_report(out,"INPUT cursor_mode=%d experience_started=%u\n",int(navigation.cursor),notifications.experience_started);
                            if(direct_pad){
                                data.buttons=navigation.routed_buttons();
                                if(navigation.using_gamepad()){
                                    // Finish a Play click before the pad takes ownership of Cross.
                                    if(pointer.click||pointer.back){
                                        auto release=pointer.update(false,0,128,128,0);
                                        if(!activity->pointer_input(input_exports,release.x,release.y,0,0,false,
                                            release.click_changed?0:-1,release.back_changed?0:-1))return 1;
                                        ++input_events;
                                    }
                                    if(active){
                                        const cordial::GamepadSample sample{data.buttons,data.leftStick.x,data.leftStick.y,
                                            data.rightStick.x,data.rightStick.y,data.analogButtons.l2,data.analogButtons.r2};
                                        if(!gamepad.update(sample,send_gamepad))return 1;
                                    }else if(!gamepad.disconnect(send_gamepad))return 1;
                                    data.buttons=0;data.leftStick.x=data.leftStick.y=128;
                                }else if(navigation.playing()){
                                    if(!gameplay.keys(active?data.buttons:0,active?data.leftStick.x:128,
                                                      active?data.leftStick.y:128,send_pad_key))return 1;
                                    data.leftStick.x=data.leftStick.y=128; // D-pad still moves the UI pointer.
                                    const float scale=500.f*std::clamp(dt,0.f,.1f);
                                    const float dx=active?cordial::GameplayPad::look(data.rightStick.x)*scale:0;
                                    const float dy=active?cordial::GameplayPad::look(data.rightStick.y)*scale:0;
                                    const bool turn=dx!=0 || dy!=0;
                                    if(turn || looking){
                                        if(!activity->pointer_input(input_exports,pointer.x,pointer.y,dx,dy,turn,-1,-1,
                                                                    turn==looking?-1:int(turn)))return 1;
                                        if(turn!=looking)cordial::diagnostic_report(out,"INPUT gameplay camera=%d\n",turn);
                                        looking=turn;
                                    }else if(gameplay.held && pointer_sent){
                                        if(!activity->pointer_input(input_exports,pointer.x,pointer.y,0,0,true,-1,-1))return 1;
                                    }
                                }else{
                                    if(!stop_gameplay())return 1;
                                }
                            }
                            auto change=pointer.update(result>=0&&data.connected,data.buttons,data.leftStick.x,data.leftStick.y,dt);
                            if((!pointer_sent&&!navigation.using_gamepad())||change.moved||change.click_changed||change.back_changed){
                                if(!activity->pointer_input(input_exports,change.x,change.y,change.dx,change.dy,!pointer_sent||change.moved,change.click_changed?int(change.click):-1,change.back_changed?int(change.back):-1)){cordial::diagnostic_report(out,"FAIL input dispatch: %s\n",activity->error());return 1;}
                                pointer_sent=true;control_pointer_known=true;control_pointer_x=change.x;control_pointer_y=change.y;++input_events;
                                if(verbose_probe_log)cordial::diagnostic_report(out,"INPUT %s x=%.1f y=%.1f click=%d back=%d\n",scripted_click?"synthetic-test":"scePad",change.x,change.y,change.click_changed?int(change.click):-1,change.back_changed?int(change.back):-1);
                            }else if(active&&navigation.playing()&&!navigation.native&&!gameplay.held&&!looking&&!change.click&&!change.back){
                                pad_hover_idle=true;
                            }
                            if(wheel&&wheel_export){
                                if(!activity->wheel_input(wheel_export,change.x,change.y,wheel)){
                                    cordial::diagnostic_report(out,"FAIL pad wheel: %s\n",activity->error());return 1;
                                }
                                ++input_events;
                                if(verbose_probe_log)cordial::diagnostic_report(out,"INPUT wheel x=%.1f y=%.1f steps=%d\n",change.x,change.y,wheel);
                            }
                        }
                        if(notifications.experience_started!=experience_started||notifications.game_loaded!=game_loaded){
                            if(notifications.game_loaded!=game_loaded && cordial::asset_io::mutations.load())
                                cordial::cache_permission_probe(out,cache+"/rbx-storage",cordial::save_cache::contains(cache)?0666:0600);
                            cordial_resource_event(JOIN_PHASE,notifications.experience_started,notifications.game_loaded,0,nullptr,0);
                            experience_started=notifications.experience_started;game_loaded=notifications.game_loaded;
                            cordial::diagnostic_report(out,"EXPERIENCE start_notifications=%u loaded_notifications=%u; gameplay unverified\n",experience_started,game_loaded);
                        }
                        auto seed_now=cordial::MonotonicClock::now();
                        if(game_seed.due(experience_started,game_loaded,std::chrono::duration_cast<std::chrono::milliseconds>(seed_now.time_since_epoch()).count(),cordial_egl_presentations())
                           &&game_seed_enabled&&(!direct_pad||pad_hover_idle)&&control_pointer_known&&!text_dialog.active()&&!activity->textbox_snapshot().requested){
                            if(!activity->pointer_input(input_exports,control_pointer_x,control_pointer_y,0,0,true,-1,-1)){cordial::diagnostic_report(out,"FAIL game seed pointer\n");return 1;}
                            ++game_seed_events;
                            cordial::diagnostic_report(out,"INPUT game seed hover=%u start=%u loaded=%u\n",game_seed_events,experience_started,game_loaded);
                        }
                        if(web&&!web->poll()){cordial::diagnostic_report(out,"FAIL %s\n",web->error());return 1;}
                        if(web&&web->deliveries()!=web_deliveries){web_deliveries=web->deliveries();cordial::diagnostic_report(out,"WEB inbound callbacks returned=%u; authentication unverified\n",web_deliveries);}
                        if(cordial::MonotonicClock::now()>=looper_report){
                            for(const auto& l:cordial::looper_snapshots())
                                cordial::diagnostic_report(out,"LOOPER id=%llu polls=%llu callbacks=%llu timeouts=%llu errors=%llu wakes=%llu registered=%u pending=%u timeout_ms=%d idle_sleeps=%llu\n",
                                    (unsigned long long)l.id,(unsigned long long)l.polls,(unsigned long long)l.callbacks,(unsigned long long)l.timeouts,(unsigned long long)l.errors,(unsigned long long)l.wakes,l.registrations,l.pending,l.last_timeout,(unsigned long long)l.idle_sleeps);
                            looper_report=cordial::MonotonicClock::now()+std::chrono::seconds(10);
                        }
                        ++polls;
                        if(cordial::MonotonicClock::now()>=heartbeat){
                            /* Physical 0.58/0.59 trials proved that Roblox needs the unthrottled
                             * zero-timeout pump to reach its first client presentation on PS4.
                             * After that boundary, the sampled Orbis cadence still relieves the
                             * idle loop without blocking startup. */
                            cordial::set_looper_idle_backoff(cordial_egl_presentations()>=1 &&
                                access("/data/cordial-looper-spin",F_OK)!=0);
                            cordial::diagnostic_report(out,"OBSERVE presentations=%u polls=%u input_events=%u monotonic_us=%llu\n",
                                cordial_egl_presentations(),polls,input_events,(unsigned long long)cordial_menu_profile_clock());
#ifdef CORDIAL_ORBIS
                            cordial::diagnostic_report(out,"NATIVE heap_direct_backing=%zu\n",cordial_native_heap_backed_bytes());
                            cordial::abi_bridge::log_stats_if_changed(out);
#endif
                            cordial::poll_player_resources();
                            cordial_flow_report();
                            cordial_menu_profile_report(cordial_egl_presentations(),input_events);
                            heartbeat=cordial::MonotonicClock::now()+std::chrono::seconds(1);
                        }
                    }
                    cordial::set_looper_idle_backoff(false);
                    if(!stop_gameplay())return 1;
                    if(!release_diagnostic_key()){cordial::diagnostic_report(out,"FAIL final key release\n");return 1;}
                    if(pad_enabled||scripted_click){
                        auto release=pointer.update(false,0,128,128,0);
                        if(release.click_changed||release.back_changed)activity->pointer_input(input_exports,release.x,release.y,0,0,false,release.click_changed?0:-1,release.back_changed?0:-1);
                        if(pad_handle>=0)scePadClose(pad_handle);
                        cordial::diagnostic_report(out,"INPUT completed events=%u scripted_phase=%u\n",input_events,test_phase);
                    }
                    if(text_roundtrip&&text_test_phase!=5){cordial::diagnostic_report(out,"FAIL text roundtrip incomplete phase=%u\n",text_test_phase);return 1;}
                    if(scripted_text&&!text_roundtrip&&(!text_dialog.active()||!dialog_sustained)){cordial::diagnostic_report(out,"FAIL synthetic text dialog did not remain open after release\n");return 1;}
                    if(scripted_text&&!text_dialog.opened()){cordial::diagnostic_report(out,"FAIL synthetic text focus did not open dialog\n");return 1;}
                    const unsigned after=cordial_egl_presentations();
#ifdef CORDIAL_ORBIS
                    cordial_native_allocation_profile_end(out);
#endif
                    cordial::heap_bookkeeping_report(out);
                    const auto helper=activity->helper_snapshot();
                    cordial::diagnostic_report(out,"END client main looper observation polls=%u presentations_before=%u presentations_after=%u flags_loaded=%u flags_failed=%u app_ready_bytes=%zu\n",polls,before,after,helper.flags_loaded,helper.flags_failed,helper.app_ready.size());
                    cordial::diagnostic_report(out,"OBSERVED engine notifications game_loaded=%u orientation_changes=%u; neither proves rendering or gameplay\n",helper.game_loaded,helper.orientation_changes);
                    cordial::diagnostic_report(out,"PASS client Activity and bounded main looper observation; rendering unverified\n");
                    cordial::diagnostic_report(out,after>before?"OBSERVED client EGL presentations; frame content unverified\n":"BLOCKED client EGL presentations remain unchanged; rendering unavailable\n");

                    cordial::diagnostic_report(out,"BEGIN client Activity teardown\n");
                    if(!activity->stop()){cordial::diagnostic_report(out,"FAIL client Activity teardown: %s\n",activity->error());return 1;}
                    cordial::diagnostic_report(out,"END client Activity teardown; process finalization unverified\n");
                    const auto grace=cordial::MonotonicClock::now()+std::chrono::milliseconds(500);
                    while(cordial::MonotonicClock::now()<grace)poll(50,nullptr,nullptr,nullptr);
                    cordial::diagnostic_report(out,"END client teardown looper grace\n");
#endif
                }
            } catch(const std::exception& error){cordial::diagnostic_report(out,"FAIL client JNI_OnLoad exception: %s\n",error.what());return 1;}
            catch(...){cordial::diagnostic_report(out,"FAIL client JNI_OnLoad unknown exception\n");return 1;}
        }
#endif
        // Native workers retain this diagnostic stream through finalization.
        // Closing it here would leave their JNI/Activity traces dangling.
        cordial::diagnostic_report(out,"BEGIN client process finalization\n");std::fflush(out);return 0;
    }
    const char* error = linker::dlerror();
    cordial::diagnostic_report(out, "CLIENT LOAD REFUSED: %s\n", error ? error : "missing diagnostic");
    if (!error) return 1;
#ifdef CORDIAL_NATIVE_GL
    return 1;
#else
    if (!std::strstr(error,"library \"libGLESv2.so\" not found")) return 1;
#endif
    cordial::diagnostic_report(out, "PASS client missing platform prerequisite reported; client NOT started\n");
    cordial::boundary_trace_log.store(nullptr,std::memory_order_release);
    if (out != stdout) std::fclose(out);
    return 0;
}
