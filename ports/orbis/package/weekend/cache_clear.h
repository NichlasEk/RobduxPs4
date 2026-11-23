#pragma once
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#ifdef CORDIAL_ORBIS
#include "../../linker/io.h"
#include <orbis/SaveData.h>
#include <orbis/UserService.h>
#endif

namespace robdux_menu {
#ifdef CORDIAL_ORBIS
struct DirChild { std::string name; uint8_t type; };
inline bool list_orbis_dir(const std::string& path, std::vector<DirChild>& children) {
    // OpenOrbis bits/fcntl.h defines FreeBSD O_DIRECTORY (0400000), O_NOFOLLOW (0400),
    // and O_CLOEXEC (04000000), matching ports/orbis/runtime/directories.cpp.
    // Do not call sceKernelFstat on directory descriptors (fails/mismatches on Orbis).
    int fd=::open(path.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return false;
    alignas(8) unsigned char buffer[8192];
    bool ok=true;
    for(;;) {
        ssize_t count=0;
        do {
            count=::getdents(fd,reinterpret_cast<dirent*>(buffer),sizeof(buffer));
        } while(count<0 && errno==EINTR);
        if(count<0){ok=false;break;}
        if(count==0)break;
        if(static_cast<size_t>(count)>sizeof(buffer)){errno=EIO;ok=false;break;}
        size_t pos=0;
        while(pos<static_cast<size_t>(count)) {
            const unsigned char* p=buffer+pos;
            size_t remaining=static_cast<size_t>(count)-pos;
            if(remaining<9){errno=EIO;ok=false;break;}
            uint32_t ino=0;uint16_t reclen=0;
            std::memcpy(&ino,p,sizeof(ino));
            std::memcpy(&reclen,p+4,sizeof(reclen));
            uint8_t dtype=p[6],namlen=p[7];
            const auto* term=reclen>=9 && reclen<=remaining
                ? static_cast<const unsigned char*>(std::memchr(p+8,0,reclen-8)) : nullptr;
            if(!term || static_cast<size_t>(term-(p+8))!=namlen){
                errno=EIO;ok=false;break;
            }
            pos+=reclen;
            if(!ino)continue;
            const char* name=reinterpret_cast<const char*>(p+8);
            if(!std::strcmp(name,".") || !std::strcmp(name,".."))continue;
            children.push_back({std::string(name,namlen),dtype});
        }
        if(!ok)break;
    }
    int saved=errno;
    if(::close(fd)<0){if(ok)saved=errno;ok=false;}
    if(!ok)errno=saved;
    return ok;
}
#endif

// Never follow links while clearing cached content.
inline bool remove_cache_tree(const std::string& path, unsigned& removed, int known_dtype=-1) {
#ifdef CORDIAL_ORBIS
    // PS4 sandbox rejects native lstat on /data with EPERM (1). Non-zero non-dir
    // d_type values (regular files, symlinks) unlink directly; top-level (-1),
    // DT_UNKNOWN (0), and DT_DIR (4) probe atomically via O_DIRECTORY|O_NOFOLLOW.
    if(known_dtype>0 && known_dtype!=4) {
        if(::unlink(path.c_str())<0)return errno==ENOENT;
        ++removed;
        return true;
    }
    std::vector<DirChild> children;
    if(!list_orbis_dir(path,children)) {
        if(errno==ENOENT)return true;
        if(known_dtype<=0 && (errno==ENOTDIR || errno==EMLINK || errno==ELOOP)) {
            if(::unlink(path.c_str())<0)return errno==ENOENT;
            ++removed;
            return true;
        }
        return false;
    }
    bool ok=true;
    int first_err=0;
    for(const auto& child:children) {
        if(!remove_cache_tree(path+"/"+child.name,removed,static_cast<int>(child.type))) {
            if(ok)first_err=errno;
            ok=false;
        }
    }
    if(ok && ::rmdir(path.c_str())<0 && errno!=ENOENT){first_err=errno;ok=false;}
    if(!ok && first_err)errno=first_err;
    return ok;
#else
    (void)known_dtype;
    struct stat info{};
    int status=::lstat(path.c_str(),&info);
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
#endif
}
#ifdef CORDIAL_ORBIS
inline bool clear_game_cache(FILE* log) {
    unsigned removed=0;
    const std::string root="/data/robdux-weekend-activity-v2";
    const char* const targets[]={
        "/cache",
        "/rbx-storage",
        "/appData/rbx-storage",
        "/appData/rbx-storage-sc",
        "/appData/rbx-storage.db",
        "/appData/rbx-storage.db-wal",
        "/appData/rbx-storage.db-shm",
        "/appData/rbx-storage.id",
        "/appData/OTAPatchBackups",
        "/UniversalApp_cache",
        "/UniversalApp_cache_checksum",
    };
    bool ok=true;
    int first_error=0;
    for(const char* rel:targets) {
        if(!remove_cache_tree(root+rel,removed)) {
            if(ok)first_error=errno;
            ok=false;
        }
    }
    // Also clean any interrupted UniversalApp_cache.tmp.* or _memProfStorage*.json scratch files.
    for(const std::string& dir:{root, root+"/appData/LocalStorage"}) {
        std::vector<DirChild> entries;
        if(list_orbis_dir(dir,entries)) {
            for(const auto& e:entries) {
                if(e.type==4)continue;
                if(e.name.rfind("UniversalApp_cache.tmp.",0)==0 || e.name.rfind("_memProfStorage",0)==0) {
                    if(::unlink((dir+"/"+e.name).c_str())==0)++removed;
                }
            }
        }
    }
    std::fprintf(log,"MENU cache_clear activity_ok=%d removed=%u error=%d\n",ok,removed,ok?0:first_error);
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
