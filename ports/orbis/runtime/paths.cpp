#include "paths.h"
#include "save_cache.h"
#include "../linker/io.h"
#include <mutex>
#include <cerrno>
#include <cstdlib>
#include <unistd.h>
#include <sys/stat.h>
namespace {
std::mutex directory_mutex;
std::string initial_directory;
bool used=false,configured=false;
bool initialise() {
    if(configured)return true;
#ifdef CORDIAL_ORBIS
    initial_directory="/app0";
#else
    char* path=::getcwd(nullptr,0);
    if(!path)return false;
    initial_directory=path;std::free(path);
#endif
    configured=true;return true;
}
}
namespace cordial {
bool set_initial_guest_directory(const char* directory) {
    std::lock_guard<std::mutex> lock(directory_mutex);
    if(used||configured){errno=EBUSY;return false;}
    if(!directory||directory[0]!='/'){errno=EINVAL;return false;}
    struct stat info{};
    if(cordial_loader_stat(directory,&info)<0)return false;
    if(!S_ISDIR(info.st_mode)){errno=ENOTDIR;return false;}
    initial_directory=directory;
    while(initial_directory.size()>1&&initial_directory.back()=='/')initial_directory.pop_back();
    configured=true;return true;
}
bool guest_directory(std::string& directory) {
    std::lock_guard<std::mutex> lock(directory_mutex);
    if(!initialise())return false;
    used=true;directory=initial_directory;return true;
}
bool guest_path(const char* path,std::string& absolute) {
    if(!path){errno=EFAULT;return false;}
    std::string base;if(!guest_directory(base))return false;
    // Preserve empty paths and dot/symlink traversal for the native filesystem.
    // Lexical normalisation would incorrectly fold a symlink followed by '..'.
    if(!*path||*path=='/')absolute=path;
    else absolute=base+(base=="/"?"":"/")+path;
    cordial::save_cache::translate(absolute);
    return true;
}
}
