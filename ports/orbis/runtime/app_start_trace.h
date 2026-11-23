#pragma once
#include "diagnostic_report.h"
#include <pthread.h>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "monotonic_clock.h"
namespace cordial {
// Metadata only. One bounded log per AppBridge step across all producer threads.
inline std::atomic<FILE*> app_start_log{nullptr};
inline std::atomic<FILE*> boundary_trace_log{nullptr};
inline MonotonicClock::time_point boundary_trace_epoch{};
inline std::atomic<unsigned> boundary_path_events{0};
inline long long boundary_elapsed_ms(){
    const auto e=boundary_trace_epoch;
    if(e==MonotonicClock::time_point{})return 0;
    return std::chrono::duration_cast<std::chrono::milliseconds>(MonotonicClock::now()-e).count();
}
inline bool is_system_pseudo_path(const std::string& p){
    return p=="/proc" || p.compare(0,6,"/proc/")==0 ||
           p=="/sys"  || p.compare(0,5,"/sys/")==0  ||
           p=="/dev"  || p.compare(0,5,"/dev/")==0  ||
           p=="/etc"  || p.compare(0,5,"/etc/")==0;
}
inline void note_system_path_op(const char* op,const std::string& path,long rc,int err,const void* caller){
    FILE* out=boundary_trace_log.load(std::memory_order_acquire);
    if(!out || !is_system_pseudo_path(path))return;
    static std::mutex seen_mutex;
    static std::vector<std::string> seen;
    const std::string key=std::string(op)+":"+path;
    bool first=false;
    {
        std::lock_guard<std::mutex> lock(seen_mutex);
        if(seen.size()<64){
            first=true;
            for(const auto& item:seen)if(item==key){first=false;break;}
            if(first)seen.push_back(key);
        }
    }
    if(first)diagnostic_report(out,"BOUNDARY_TRACE ms=%lld op=%s path=%s rc=%ld errno=%d caller=%p\n",
        boundary_elapsed_ms(),op,path.c_str(),rc,err,caller);
}
inline std::atomic<unsigned> app_start_sequence{0};
inline std::atomic<unsigned> app_start_step{0};
// Remember only the player log opened for writing by this process.
inline std::atomic<unsigned> player_log_state{0};
inline char player_log_path[1024]{};
inline void remember_player_log(const std::string& path){
    constexpr char prefix[]="/data/cordial-activity/appData/logs/";
    constexpr char weekend_prefix[]="/data/robdux-weekend-activity-v2/appData/logs/";
    constexpr char suffix[]="_last.log";
    if(path.size()>=sizeof(player_log_path)||path.size()<sizeof(prefix)+sizeof(suffix)-2||
       (path.compare(0,sizeof(prefix)-1,prefix)!=0 && path.compare(0,sizeof(weekend_prefix)-1,weekend_prefix)!=0)||
       path.compare(path.size()-sizeof(suffix)+1,sizeof(suffix)-1,suffix)!=0)return;
    unsigned idle=0;
    if(!player_log_state.compare_exchange_strong(idle,1))return;
    std::memcpy(player_log_path,path.c_str(),path.size()+1);
    player_log_state.store(2,std::memory_order_release);
}
inline void report_player_start(FILE* out,const char* checkpoint){
    int saved=errno;
    FILE* file=player_log_state.load(std::memory_order_acquire)==2?std::fopen(player_log_path,"rb"):nullptr;
    struct Marker {const char* name; const char* text; unsigned first_line;};
    Marker markers[]={
        {"bridge","[FLog::JNIAppBridge] nativeAppBridgeV2Init:",0},
        {"starter","[FLog::SingleSurfaceApp] initializeWithAppStarter",0},
        {"singleton","[FLog::SingleSurfaceApp] initializeSingleton",0},
        {"content","[FLog::Output] setAssetFolder ",0},
        {"extra-content","[FLog::Output] setExtraAssetFolder ",0},
        {"prior-crashes","[FLog::Output] Evaluating deferred inferred crashes",0},
        {"ota","[FLog::SingleSurfaceApp] registerForForceOTAUpdateAvailableConnection",0},
        {"native","[FLog::SingleSurfaceApp] setStage: (stage:Native)",0},
        {"controllers","[FLog::SingleSurfaceApp] instantiate controllers",0},
        {"coordinator","[FLog::SingleSurfaceApp] instantiate experience coordinator",0},
        {"lua","[FLog::SingleSurfaceApp] initializeLuaAppWithLoggedInUser",0},
        {"lua-initialized","stage:InitializedLuaApp",0},
        {"start-lua","[FLog::SingleSurfaceApp] startLuaApp:",0},
        {"return-lua","[FLog::SingleSurfaceApp] returnToLuaAppInternal:",0},
        {"lua-running","stage:LuaApp",0}
    };
    unsigned line_number=1;
    long bytes=0;
    bool readable=file!=nullptr;
    int error=readable||player_log_state.load()!=2?0:errno;
    if(file){
        char line[2048];
        while(bytes<1048576 && std::fgets(line,sizeof(line),file)){
            bytes+=std::strlen(line);
            for(auto& marker:markers)
                if(!marker.first_line && std::strstr(line,marker.text))marker.first_line=line_number;
            if(std::strchr(line,'\n'))++line_number;
        }
        if(std::ferror(file))error=errno;
        std::fclose(file);
    }
    diagnostic_report(out,"PLAYER_START checkpoint=%s opened=%d readable=%d bytes=%ld error=%d\n",
                      checkpoint,player_log_state.load()==2,readable,bytes,error);
    for(const auto& marker:markers)
        diagnostic_report(out,"PLAYER_STAGE checkpoint=%s stage=%s first_line=%u\n",
                          checkpoint,marker.name,marker.first_line);
    errno=saved;
}
// A bounded observer owns its thread and joins before the caller can close out.
// Only native log metadata is read; no guest functions or session files.
class AppStartObserver {
    std::atomic<bool> done{false};
    std::thread worker;
public:
    explicit AppStartObserver(FILE* out,bool enabled){
        if(!enabled)return;
        worker=std::thread([this,out]{
            const auto start=MonotonicClock::now();
            for(unsigned sample=0;sample<120&&!done.load();++sample){
                report_player_start(out,"appbridge-watch");
                FILE* file=std::fopen("/data/cordial-gl-diagnostic.log","rb");
                unsigned compiled=0,failed=0,linked=0;long bytes=0;
                char line[2048]{};
                if(file){
                    while(bytes<4*1024*1024 && std::fgets(line,sizeof(line),file)){
                        bytes+=std::strlen(line);
                        if(!std::strncmp(line,"SHADER_COMPILE ",15))++compiled;
                        if(!std::strncmp(line,"SHADER_FAILURE ",15))++failed;
                        if(!std::strncmp(line,"PROGRAM_LINK ",13))++linked;
                    }
                    std::fclose(file);
                }
                const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(MonotonicClock::now()-start).count();
                diagnostic_report(out,"APPBRIDGE_WATCH sample=%u elapsed_ms=%lld graphics_bytes=%ld compiled=%u failed=%u linked=%u\n",
                                  sample,(long long)elapsed,bytes,compiled,failed,linked);
                for(unsigned i=0;i<20&&!done.load();++i)usleep(100000);
            }
        });
    }
    ~AppStartObserver(){done.store(true);if(worker.joinable())worker.join();}
};
inline void app_start_result(const char* operation,long detail,long result,void* caller){
    auto* log=app_start_log.load(std::memory_order_acquire);
    if(!log)return;
    const int saved=errno;
    const unsigned seq=app_start_sequence.fetch_add(1,std::memory_order_relaxed);
    if(seq<1024)
        diagnostic_report(log,"APP_START step=%u seq=%u thread=%lx op=%s detail=%ld result=%ld caller=%p\n",
            app_start_step.load(),seq,(unsigned long)pthread_self(),operation,detail,result,caller);
    else if(seq==1024)diagnostic_report(log,"APP_START trace limit reached\n");
    errno=saved;
}
}
