#pragma once
#include "save_cache.h"
#include "activity_directory.h"
#include "cache_permission_probe.h"
#include <orbis/SaveData.h>
#include <orbis/UserService.h>
#include <cstring>

namespace cordial::save_cache {
extern "C" int query_save_cache(const OrbisSaveDataMountPoint*,OrbisSaveDataMountInfo*) __asm__("sceSaveDataGetMountInfo");
inline OrbisSaveDataMountPoint point{};
inline int64_t available(){
    OrbisSaveDataMountInfo info{};
    int rc=query_save_cache(&point,&info);
    bool valid=!rc && info.blocks && info.freeBlocks<=info.blocks && info.blocks<=ORBIS_SAVE_DATA_BLOCKS_MAX;
    auto bytes=valid?int64_t(info.freeBlocks*ORBIS_SAVE_DATA_BLOCK_SIZE):int64_t(-1);
    std::fprintf(report,"SAVE_CACHE quota_rc=%x blocks=%llu free=%llu available=%lld\n",rc,
        (unsigned long long)info.blocks,(unsigned long long)info.freeBlocks,(long long)bytes);
    std::fflush(report);
    return bytes;
}
inline bool start(FILE* out,const std::string& activity){
    root=activity;report=out; // Scratch allocation also works on the activity filesystem.
    OrbisSaveDataMount2 params{};
    OrbisSaveDataDirName name={"RobduxCacheV1"};
    OrbisSaveDataMountResult result{};
    params.dirName=&name;
    params.blocks=8192; // 256 MiB, including the observed 100 MiB scratch file.
    params.mountMode=ORBIS_SAVE_DATA_MOUNT_MODE_RDWR;
    int rc=sceUserServiceGetInitialUser(&params.userId);
    if(!rc)rc=sceSaveDataInitialize3(0);
    if(!rc){
        auto open_cache=[&]{
            result={};
            params.mountMode=ORBIS_SAVE_DATA_MOUNT_MODE_RDWR;
            int status=sceSaveDataMount2(&params,&result);
            if(unsigned(status)==0x809f0008u){
                params.mountMode|=ORBIS_SAVE_DATA_MOUNT_MODE_CREATE;
                status=sceSaveDataMount2(&params,&result);
            }
            std::fprintf(out,"SAVE_CACHE volume=%s rc=%x\n",name.data,status);
            return status;
        };
        rc=open_cache();
        if(unsigned(rc)==0x809f000fu){ // BROKEN, preserve the original volume.
            name=OrbisSaveDataDirName{"RobduxCacheV2"};
            rc=open_cache();
        }
    }
    std::fprintf(out,"SAVE_CACHE mount_rc=%x\n",rc);std::fflush(out);
    if(rc)return false;
    std::memcpy(point.data,result.mountPathName,sizeof(point.data));
    if(!std::memchr(point.data,0,sizeof(point.data)) || point.data[0]!='/' || available()<0){
        sceSaveDataUmount(&point);return false;
    }
    std::string location(point.data);
    while(location.size()>1 && location.back()=='/')location.pop_back();
    const auto cache=location+"/cache";
    const auto resources=cache+"/rbx-storage";
    if(!ensure_activity_directory(out,"savedata-cache",cache.c_str(),0777) ||
       !ensure_activity_directory(out,"savedata-rbx-storage",resources.c_str(),0777) ||
       !cache_permission_probe(out,resources,0666)){
        int unmount=sceSaveDataUmount(&point);
        std::fprintf(out,"SAVE_CACHE prepare_failed unmount_rc=%x\n",unmount);
        return false;
    }
    mount=location;
    return true;
}
}
