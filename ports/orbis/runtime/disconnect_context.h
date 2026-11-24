#pragma once
#include "../linker/io.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <dirent.h>
namespace cordial {
// Export only known diagnostic vocabulary and numeric reason/status fields.
// Never forward a whole player-log line, a URL, an account ID or a ticket.
inline void disconnect_fields(FILE* out,long offset,std::string line){
    for(char& c:line)c=char(std::tolower(static_cast<unsigned char>(c)));
    std::string fields;
    for(auto term:{"disconnect","raknet","replicator","networkclient","connectionlost","connection lost",
            "timeout","timed out","heartbeat","kicked","server initiated","client initiated",
            "packet","handshake","authentication","integrity","hash mismatch","corrupt","missing",
            "contentprovider","assetdelivery","failed to load","teleport","join","error","failure"}){
        if(line.find(term)!=std::string::npos){fields+=' ';fields+=term;}
    }
    // Export only known subsystem tags, service classes and diagnostic phrases.
    for(auto tag:{"[flog::network]","[flog::error]","[flog::httptraceerror]","[flog::websockettraceerror]",
                  "[flog::networkclient]","[flog::networkpacketcache]","[flog::raknet]","[flog::output]",
                  "[dflog::networkclient]","[dflog::rbxstorage]","[flog::datamodelpatchconfigurer]",
                  "[flog::tombstonecache]","[dflog::flagcache]","[dflog::atomiccachewrite]",
                  "[flog::sessiontransitionfsm]","sessiontransitionfsm","entered play session",
                  "sent play session success","session history","[flog::clientruninfo]",
                  "[dflog::sqlite]","sqlite3_error_log","failed to open database","failed to initialize",
                  "low disk space","available disk space",
                  "rbxstorage::init","blake3","sqlite","multicache","connectmode","peer disconnected",
                  "connection accepted","acktimeout","isoutgoingdatawaiting",
                  "curl","dns","resolve","ssl","tls","httpresponse","httpresponse(", "websocket",
                  "connection reset","connection refused","connect timeout","operation timed out",
                  "connectionlosttimeout","id_connection_lost","id_disconnection_notification",
                  "keepalive","keep-alive","assetdelivery.roblox.com","gamejoin.roblox.com",
                  "presence.roblox.com","apis.roblox.com","silver.roblox.com","client-telemetry.roblox.com",
                  "avatar.roblox.com","rbxcdn.com","replication","udmux","failed to fallocate","for mmap","_memprofstorage",
                  "universalapp_cache","connection timed out"}){
        if(line.find(tag)!=std::string::npos){fields+=' ';fields+=tag;}
    }
    for(auto label:{"reason","reasoncode","disconnectreason","disconnect reason","code","errorcode","status","http status","curlcode","curl error","neterror","httperror","httpresponse(","elapsed","timeoutms","timems","connectiontime","dbopencount","rc"}){
        size_t pos=line.find(label);
        if(pos==std::string::npos)continue;
        pos+=std::strlen(label);
        while(pos<line.size() && std::strchr(" :=\t\"",line[pos]))++pos;
        size_t first=pos;
        while(pos<line.size() && line[pos]>='0' && line[pos]<='9')++pos;
        if(pos>first && pos-first<=10){fields+=' ';fields+=label;fields+='=';fields+=line.substr(first,pos-first);}
    }
    if(!fields.empty())std::fprintf(out,"offset=%ld%s\n",offset,fields.c_str());
}
inline void disconnect_window(FILE* input,FILE* output,long center){
    const long begin=center>8192?center-8192:0;
    if(std::fseek(input,begin,SEEK_SET))return;
    char line[4096];
    if(begin)std::fgets(line,sizeof(line),input);
    for(long at=std::ftell(input);at>=0 && at<center+8192 && std::fgets(line,sizeof(line),input);at=std::ftell(input))
        disconnect_fields(output,at,line);
    std::fflush(output);
}
inline bool captured_disconnect(FILE* file,long offset){
    if(std::fseek(file,offset,SEEK_SET))return false;
    char line[4096];if(!std::fgets(line,sizeof(line),file))return false;
    for(char* p=line;*p;++p)*p=char(std::tolower(static_cast<unsigned char>(*p)));
    return std::strstr(line,"304") && (std::strstr(line,"disconnect") || std::strstr(line,"missing or corrupted files"));
}
inline void recover_disconnect(const std::string& directory,FILE* report){
    DIR* files=::opendir(directory.c_str());
    if(!files){std::fprintf(report,"archive_directory_error=%d\n",errno);return;}
    struct RecentLog { long long sec=0, nsec=0, size=0; std::string path; };
    std::vector<RecentLog> logs;
    unsigned scanned=0,matched=0;bool newer=false,physical085=false;
    while(auto entry=::readdir(files)){
        std::string name(entry->d_name);
        if(name.size()<4 || name.compare(name.size()-4,4,".log")!=0)continue;
        std::string full=directory+"/"+name;
        struct stat st{};
        if(cordial_loader_stat(full.c_str(),&st)==0 && S_ISREG(st.st_mode))
            logs.push_back({(long long)st.st_mtim.tv_sec,(long long)st.st_mtim.tv_nsec,(long long)st.st_size,full});
        FILE* file=std::fopen(full.c_str(),"rb");
        if(!file)continue;
        ++scanned;
        // Three independent byte offsets in the captured physical 0.81 trace.
        if(!matched && captured_disconnect(file,1175294)&&captured_disconnect(file,1176360)&&captured_disconnect(file,1179262)){
            ++matched;
            std::fputs("source=physical-081\n",report);disconnect_window(file,report,1175294);
        }
        if(!newer && captured_disconnect(file,989542)&&captured_disconnect(file,989982)&&captured_disconnect(file,995047)){
            newer=true;std::fputs("source=physical-083\n",report);disconnect_window(file,report,989542);
        }
        if(!physical085 && captured_disconnect(file,1102734) && captured_disconnect(file,1103174) && captured_disconnect(file,1107305)){
            physical085=true;
            std::fputs("source=physical-085\n",report);disconnect_window(file,report,1102734);
        }
        std::fclose(file);
    }
    ::closedir(files);
    std::sort(logs.begin(),logs.end(),[](const RecentLog& a,const RecentLog& b){
        if(a.sec!=b.sec)return a.sec>b.sec;
        if(a.nsec!=b.nsec)return a.nsec>b.nsec;
        return a.path>b.path;
    });
    for(size_t i=0;i<logs.size() && i<4;++i){
        FILE* file=std::fopen(logs[i].path.c_str(),"rb");
        if(!file)continue;
        std::fprintf(report,"source=archive-recent rank=%zu bytes=%lld\n",i,logs[i].size);
        char line[4096];
        long first_304=-1;
        for(long at=0;std::fgets(line,sizeof(line),file);at=std::ftell(file)){
            std::string low(line);
            for(char& c:low)c=char(std::tolower(static_cast<unsigned char>(c)));
            if(low.find("[dflog::rbxstorage]")!=std::string::npos || low.find("connection accepted")!=std::string::npos)
                disconnect_fields(report,at,line);
            if(first_304<0 && low.find("304")!=std::string::npos &&
               (low.find("disconnect")!=std::string::npos || low.find("missing or corrupted files")!=std::string::npos))
                first_304=at;
            if(at<0)break;
        }
        if(first_304>=0){
            std::fprintf(report,"source=archive-recent-304 rank=%zu offset=%ld\n",i,first_304);
            disconnect_window(file,report,first_304);
        }
        std::fclose(file);
    }
    std::fprintf(report,"archive_scanned=%u matched=%u matched_083=%u recent=%zu\n",scanned,matched,unsigned(newer),logs.size());
    std::fflush(report);
}
}
