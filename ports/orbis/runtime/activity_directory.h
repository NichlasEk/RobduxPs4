#pragma once
#include "../linker/io.h"
#include <cerrno>
#include <cstdio>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
namespace cordial {
inline bool ensure_activity_directory(FILE* report,const char* label,const char* path,mode_t mode=0700){
    struct stat info{};
    if(cordial_loader_stat(path,&info)==0){
        bool directory=S_ISDIR(info.st_mode);
        std::fprintf(report,"ACTIVITY_DIR name=%s exists=1 directory=%d\n",label,directory);
        return directory;
    }
    int lookup_error=errno;
#ifdef CORDIAL_ORBIS
    int rc=sceKernelMkdir(path,mode);
#else
    int rc=::mkdir(path,mode);
#endif
    // Check the object itself, including when another creator won the race.
    int lookup=cordial_loader_stat(path,&info);
    int error=lookup?errno:0;
    bool directory=lookup==0 && S_ISDIR(info.st_mode);
    std::fprintf(report,"ACTIVITY_DIR name=%s prior_errno=%d mkdir_rc=%#x stat_errno=%d directory=%d\n",
                 label,lookup_error,unsigned(rc),error,directory);
    return directory;
}
}
