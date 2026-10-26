#include "epoll_ownership.h"
#include "providers.h"
#include "event_counter.h"
#include "paths.h"
#include "error.h"
#include "stat_abi.h"
#include "../linker/io.h"
#include <cerrno>
#include <cstring>
extern "C" int* cordial_guest_errno();
namespace cordial {
AndroidStat android_stat(const struct stat& n) {
    static_assert(S_IFMT==0170000&&S_IFREG==0100000&&S_IFDIR==0040000&&S_IFLNK==0120000,"file type bits");
    AndroidStat r{};
    r.device=n.st_dev;r.inode=n.st_ino;r.links=n.st_nlink;
    r.mode=n.st_mode;r.uid=n.st_uid;r.gid=n.st_gid;r.rdevice=n.st_rdev;
    r.size=n.st_size;r.block_size=n.st_blksize;r.blocks=n.st_blocks;
    r.access={n.st_atim.tv_sec,n.st_atim.tv_nsec};
    r.modification={n.st_mtim.tv_sec,n.st_mtim.tv_nsec};
    r.change={n.st_ctim.tv_sec,n.st_ctim.tv_nsec};
    return r;
}
}
namespace {
struct Error {
    int saved=errno;
    Error(){errno=0;}
    ~Error(){errno=saved;}
    int fail(){*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return -1;}
};
int bridge_stat(const char* path,cordial::AndroidStat* out) {
    Error error;
    if(!out){errno=EFAULT;return error.fail();}
    std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.fail();
    struct stat native{};
    if(cordial_loader_stat(absolute.c_str(),&native)<0)return error.fail();
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
int bridge_lstat(const char* path,cordial::AndroidStat* out) {
    Error error;
    if(!out){errno=EFAULT;return error.fail();}
    std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.fail();
    struct stat native{};
    if(cordial_loader_lstat(absolute.c_str(),&native)<0)return error.fail();
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
int bridge_fstat(int fd,cordial::AndroidStat* out) {
    Error error;
    // Backing socket/queue metadata is not the Android anonymous-inode contract.
    if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd)){errno=ENOTSUP;return error.fail();}
    if(!out){errno=EFAULT;return error.fail();}
    struct stat native{};
    if(cordial_loader_fstat(fd,&native)<0)return error.fail();
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
}
namespace cordial {
Symbols stat_symbols(){return {{"lstat",reinterpret_cast<void*>(&bridge_lstat)},{"stat",reinterpret_cast<void*>(&bridge_stat)},{"fstat",reinterpret_cast<void*>(&bridge_fstat)}};}
}
