#pragma once
#include "app_start_trace.h"
#include "resource_timeline.h"
#include "disconnect_context.h"
#include <cctype>
namespace cordial {
inline FILE* disconnect_report=nullptr;
inline unsigned disconnect_windows=0;
// Inspect only the engine's own player log. Export fixed categories and
// decimal asset IDs, never complete messages, requests or URLs.
inline void player_resource_line(char* line,unsigned long position){
    for(char* p=line;*p;++p)*p=char(std::tolower((unsigned char)*p));
    if(disconnect_report && (std::strstr(line,"[dflog::rbxstorage]") || std::strstr(line,"[dflog::sqlite]") ||
       std::strstr(line,"connection accepted") || std::strstr(line,"sessiontransitionfsm") ||
       std::strstr(line,"[flog::clientruninfo]"))){
        std::fputs("source=current-milestone\n",disconnect_report);
        disconnect_fields(disconnect_report,position,line);
        std::fflush(disconnect_report);
    }
    // Record the first occurrence of each timeout class even before the 304 window.
    if(disconnect_report && (std::strstr(line,"timed out") || std::strstr(line,"timeout"))){
        const unsigned group=std::strstr(line,"failed to fallocate")?1u:
            std::strstr(line,"[flog::network]")?2u:
            (std::strstr(line,"http") || std::strstr(line,"curl"))?4u:8u;
        static unsigned seen=0;
        if(!(seen & group)){
            seen|=group;
            std::fputs("source=current-first-timeout\n",disconnect_report);
            disconnect_fields(disconnect_report,position,line);
            std::fflush(disconnect_report);
        }
    }
    uint64_t asset=0;
    for(auto prefix:{"rbxassetid://","?id=","&id="}){
        auto p=std::strstr(line,prefix);
        if(!p)continue;
        p+=std::strlen(prefix);
        while(*p>='0' && *p<='9'){
            if(asset>(UINT64_MAX-9)/10){asset=0;break;}
            asset=asset*10+unsigned(*p++-'0');
        }
        if(asset)break;
    }
    const bool want_timeline=timeline::enabled.load(std::memory_order_relaxed);
    if(std::strstr(line,"disconnect") || std::strstr(line,"missing or corrupted files")){
        int code=std::strstr(line,"304")?304:0;
        if(code==304 && disconnect_report && disconnect_windows<12){
            FILE* source=std::fopen(player_log_path,"rb");
            if(source){
                ++disconnect_windows;std::fputs("source=current\n",disconnect_report);
                disconnect_window(source,disconnect_report,position);std::fclose(source);
            }
        }
        if(want_timeline)cordial_resource_event(ENGINE_DISCONNECT,asset,position,code,nullptr,0);
    }else if(want_timeline && (std::strstr(line,"failed to load") || std::strstr(line,"failed to fetch") ||
             std::strstr(line,"failed to decode") || std::strstr(line,"texture failed"))){
        cordial_resource_event(ENGINE_FAILURE,asset,position,1,nullptr,0);
    }else if(want_timeline && asset && (std::strstr(line,"fetch") || std::strstr(line,"request"))){
        cordial_resource_event(ENGINE_LOAD,asset,0,0,nullptr,0);
    }
}
inline void poll_player_resources(){
    if((!timeline::enabled.load() && !disconnect_report) || player_log_state.load(std::memory_order_acquire)!=2)return;
    static long offset=0;
    int saved=errno;
    FILE* file=std::fopen(player_log_path,"rb");
    if(file){
        if(!std::fseek(file,offset,SEEK_SET)){
            char line[4096];
            for(unsigned count=0;count<128 && std::fgets(line,sizeof(line),file);++count){
                long next=std::ftell(file);
                if(next<=offset || (!std::strchr(line,'\n') && std::feof(file)))break;
                player_resource_line(line,offset);offset=next;
            }
        }
        std::fclose(file);
    }
    errno=saved;
}
}
