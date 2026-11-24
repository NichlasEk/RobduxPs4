#include "app_start_trace.h"
#include "epoll_ownership.h"
#include "providers.h"
#include "event_counter.h"
#include "paths.h"
#include "save_cache.h"
#include "error.h"
#include "stat_abi.h"
#include "../linker/io.h"
#include <atomic>
#include <cerrno>
#include <cstring>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
extern "C" int native_fs_stat(int,void*) __asm__("_fstatfs");
extern "C" int* fs_kernel_errno() __asm__("__error");
#endif
extern "C" int* cordial_guest_errno();
namespace cordial {
int android_statvfs(const BsdFsPrefix& n,AndroidStatvfs& out){
    if(n.version!=0x20030518u || !n.bsize || !n.iosize)return 5;
    AndroidStatvfs r{};
    r.bsize=n.iosize;r.frsize=n.bsize;r.blocks=n.blocks;r.bfree=n.bfree;
    r.bavail=static_cast<uint64_t>(n.bavail);r.files=n.files;
    r.ffree=static_cast<uint64_t>(n.ffree);r.favail=r.ffree;
    r.fsid=uint64_t(n.fsid[0])|(uint64_t(n.fsid[1])<<32);r.namemax=n.namemax;
    if(n.flags&1)r.flags|=1;
    if(n.flags&8)r.flags|=2;
    if(n.flags&4)r.flags|=8;
    if(n.flags&2)r.flags|=16;
    if(n.flags&0x10000000u)r.flags|=0x400;
    if(n.flags&0x400000u)r.flags|=0x2000;
    out=r;return 0;
}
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
int bridge_fstatvfs(int fd,cordial::AndroidStatvfs* out){
    Error error;
    if(!out){errno=EFAULT;return error.fail();}
    cordial::AndroidStatvfs result{};
#ifdef CORDIAL_ORBIS
    alignas(8) unsigned char storage[4096]{};
    int* cell=fs_kernel_errno();if(!cell){*cordial_guest_errno()=38;return -1;}
    int saved=*cell;*cell=0;int rc=native_fs_stat(fd,storage);int failure=*cell;*cell=saved;
    if(rc<0){*cordial_guest_errno()=cordial::guest_error(failure?failure:EIO,false);return -1;}
    cordial::BsdFsPrefix prefix;std::memcpy(&prefix,storage,sizeof(prefix));
    int conversion=cordial::android_statvfs(prefix,result);
    if(conversion){*cordial_guest_errno()=conversion;return -1;}
#else
    struct statvfs native{};
    if(::fstatvfs(fd,&native)<0)return error.fail();
    result={native.f_bsize,native.f_frsize,native.f_blocks,native.f_bfree,native.f_bavail,native.f_files,native.f_ffree,native.f_favail,native.f_fsid,native.f_flag,native.f_namemax,{}};
#endif
    std::memcpy(out,&result,sizeof(result));return 0;
}
int bridge_statvfs(const char* path,cordial::AndroidStatvfs* out){
    Error error;
    if(!out || !path){errno=EFAULT;return error.fail();}
    std::string absolute;if(!cordial::guest_path(path,absolute))return error.fail();
#ifdef CORDIAL_ORBIS
    int fd=::open(absolute.c_str(),O_RDONLY);
    if(fd<0){cordial::note_system_path_op("statvfs",absolute,-1,errno,__builtin_return_address(0));return error.fail();}
    const int result=bridge_fstatvfs(fd,out);
    ::close(fd);
    cordial::note_system_path_op("statvfs",absolute,result,result<0?*cordial_guest_errno():0,__builtin_return_address(0));
    return result;
#else
    struct statvfs native{};
    if(::statvfs(absolute.c_str(),&native)<0){cordial::note_system_path_op("statvfs",absolute,-1,errno,__builtin_return_address(0));return error.fail();}
    cordial::note_system_path_op("statvfs",absolute,0,0,__builtin_return_address(0));
    *out={native.f_bsize,native.f_frsize,native.f_blocks,native.f_bfree,native.f_bavail,native.f_files,native.f_ffree,native.f_favail,native.f_fsid,native.f_flag,native.f_namemax,{}};
    return 0;
#endif
}
int bridge_stat(const char* path,cordial::AndroidStat* out) {
    Error error;
    if(!out){errno=EFAULT;return error.fail();}
    std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.fail();
    struct stat native{};
    const int status=cordial_loader_stat(absolute.c_str(),&native);
    cordial::note_system_path_op("stat",absolute,status,status<0?errno:0,__builtin_return_address(0));
    FILE* trace=cordial::app_start_log.load(std::memory_order_acquire);
    if(trace && cordial::app_start_step.load()==4 && (absolute=="/" || absolute=="/app0" || absolute.compare(0,6,"/app0/")==0))
        cordial::diagnostic_report(trace,"ASSET_STAT op=stat path=%s rc=%d error=%d mode=%o size=%lld\n",
            absolute.c_str(),status,status<0?errno:0,unsigned(native.st_mode),(long long)native.st_size);
    if(status<0)return error.fail();
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
int bridge_lstat(const char* path,cordial::AndroidStat* out) {
    Error error;
    if(!out){errno=EFAULT;return error.fail();}
    std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.fail();
    struct stat native{};
    const int status=cordial_loader_lstat(absolute.c_str(),&native);
    cordial::note_system_path_op("lstat",absolute,status,status<0?errno:0,__builtin_return_address(0));
    FILE* trace=cordial::app_start_log.load(std::memory_order_acquire);
    if(trace && cordial::app_start_step.load()==4 && (absolute=="/" || absolute=="/app0" || absolute.compare(0,6,"/app0/")==0))
        cordial::diagnostic_report(trace,"ASSET_STAT op=lstat path=%s rc=%d error=%d mode=%o size=%lld\n",
            absolute.c_str(),status,status<0?errno:0,unsigned(native.st_mode),(long long)native.st_size);
#ifdef CORDIAL_ORBIS
    if(status<0 && errno!=ENOENT){
        static std::atomic<unsigned> n{0};unsigned ev=n.fetch_add(1,std::memory_order_relaxed)+1;
        if(ev<=16 && cordial::save_cache::report)std::fprintf(cordial::save_cache::report,"STORAGE_IO_ERR op=lstat errno=%d\n",errno);
    }
#endif
    if(status<0)return error.fail();
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
int bridge_fstat(int fd,cordial::AndroidStat* out) {
    Error error;
    // Backing socket/queue metadata is not the Android anonymous-inode contract.
    if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd)){errno=ENOTSUP;return error.fail();}
    if(!out){errno=EFAULT;return error.fail();}
    struct stat native{};
    if(cordial_loader_fstat(fd,&native)<0){
#ifdef CORDIAL_ORBIS
        static std::atomic<unsigned> n{0};unsigned ev=n.fetch_add(1,std::memory_order_relaxed)+1;
        if(ev<=16 && cordial::save_cache::report)std::fprintf(cordial::save_cache::report,"STORAGE_IO_ERR op=fstat errno=%d\n",errno);
#endif
        return error.fail();
    }
    const auto result=cordial::android_stat(native);std::memcpy(out,&result,sizeof(result));return 0;
}
}
namespace cordial {
Symbols stat_symbols(){return {{"statvfs",reinterpret_cast<void*>(&bridge_statvfs)},{"statvfs64",reinterpret_cast<void*>(&bridge_statvfs)},{"fstatvfs",reinterpret_cast<void*>(&bridge_fstatvfs)},{"fstatvfs64",reinterpret_cast<void*>(&bridge_fstatvfs)},{"lstat",reinterpret_cast<void*>(&bridge_lstat)},{"stat",reinterpret_cast<void*>(&bridge_stat)},{"fstat",reinterpret_cast<void*>(&bridge_fstat)}};}
}
