#pragma once
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include "../../linker/io.h"
#include <orbis/SaveData.h>
#include <orbis/UserService.h>
#endif

namespace robdux_menu {
// Never follow links while clearing cached content.
inline bool remove_cache_tree(const std::string& path, unsigned& removed) {
    struct stat info{};
#ifdef CORDIAL_ORBIS
    int status=cordial_loader_lstat(path.c_str(),&info);
#else
    int status=::lstat(path.c_str(),&info);
#endif
    if(status<0)return errno==ENOENT;
    if(!S_ISDIR(info.st_mode)) {
        if(::unlink(path.c_str())<0)return false;
        ++removed;
        return true;
    }
    DIR* directory=::opendir(path.c_str());
    if(!directory)return false;
    bool ok=true;
    for(;;) {
        errno=0;
        auto* entry=::readdir(directory);
        if(!entry){if(errno)ok=false;break;}
        if(!std::strcmp(entry->d_name,".") || !std::strcmp(entry->d_name,".."))continue;
        if(!remove_cache_tree(path+"/"+entry->d_name,removed)){ok=false;break;}
    }
    if(::closedir(directory)<0)ok=false;
    if(ok && ::rmdir(path.c_str())<0)ok=false;
    return ok;
}
#ifdef CORDIAL_ORBIS
inline bool clear_game_cache(FILE* log) {
    unsigned removed=0;
    bool ok=remove_cache_tree("/data/robdux-weekend-activity-v2/cache",removed);
    std::fprintf(log,"MENU cache_clear activity_ok=%d removed=%u error=%d\n",ok,removed,ok?0:errno);
    int user=-1;
    int rc=sceUserServiceGetInitialUser(&user);
    if(!rc)rc=sceSaveDataInitialize3(0);
    if(rc){std::fprintf(log,"MENU cache_clear savedata_init=%x\n",rc);return false;}
    for(const char* value:{"RobduxCacheV1","RobduxCacheV2"}) {
        OrbisSaveDataDirName name{};
        std::snprintf(name.data,sizeof(name.data),"%s",value);
        OrbisSaveDataDelete request{};
        request.userId=user;
        request.dirName=&name;
        rc=sceSaveDataDelete(&request);
        // NOT_FOUND means that this dedicated cache volume is already clear.
        bool cleared=!rc || static_cast<unsigned>(rc)==0x809f0008u;
        std::fprintf(log,"MENU cache_clear volume=%s result=%x\n",value,rc);
        ok=cleared&&ok;
    }
    std::fflush(log);
    return ok;
}
#endif
}
