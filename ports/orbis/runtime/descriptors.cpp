#include "app_start_trace.h"
#include "surface_trace.h"
#include "file_trace.h"
#include "asset_io_trace.h"
#include "epoll_ownership.h"
#include "providers.h"
#include "event_counter.h"
#include "message_errors.h"
#include "error.h"
#include "save_cache_allocation.h"
#include "paths.h"
#include "../linker/io.h"
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <vector>
#include <new>
#include <cstdarg>
#include <cerrno>
#include <cstdint>
#include <climits>
#include <cstdio>
#include <atomic>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
extern "C" int* vector_kernel_errno() __asm__("__error");
#endif
extern "C" int* cordial_guest_errno();
extern "C" __attribute__((weak)) int cordial_epoll_owned(int){return 0;}
extern "C" __attribute__((weak)) int cordial_timer_owned(int){return 0;}
extern "C" __attribute__((weak)) long cordial_timer_read(int,void*,unsigned long){return -1;}
extern "C" __attribute__((weak)) int cordial_epoll_status(int,int,int,int*){return 0;}
namespace {
static_assert(sizeof(off_t)==8&&sizeof(ssize_t)==8&&sizeof(size_t)==8,"Android descriptor scalar ABI");
struct Error {
    int saved=errno;
    Error(){errno=0;}
    ~Error(){errno=saved;}
    template<class T>T finish(T r){if(r<0)*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);return r;}
};
int reject(int error){*cordial_guest_errno()=error;return -1;}
int open_flags(int guest,int& native) {
    // Android/Linux constants; never interpret them using Orbis O_* values.
    constexpr int create=00000100,excl=00000200,noctty=00000400,trunc=00001000;
    constexpr int append=00002000,nonblock=00004000,dsync=00010000;
    constexpr int large=00100000,directory=00200000,nofollow=00400000,cloexec=02000000,sync=04000000;
    constexpr int known=3|create|excl|noctty|trunc|append|nonblock|dsync|large|directory|nofollow|cloexec|sync;
    if((guest&3)==3)return 22;
    if(guest&~known)return 95;
    static_assert(O_RDONLY==0&&O_WRONLY==1&&O_RDWR==2,"Android/native descriptor access modes");
    native=guest&3;
#define MAP(a,b) if(guest&a)native|=b;
    MAP(create,O_CREAT) MAP(excl,O_EXCL) MAP(noctty,O_NOCTTY) MAP(trunc,O_TRUNC)
    MAP(append,O_APPEND) MAP(nonblock,O_NONBLOCK) MAP(directory,O_DIRECTORY)
    MAP(nofollow,O_NOFOLLOW) MAP(cloexec,O_CLOEXEC)
    // A full sync is a stronger guarantee than data-only synchronization.
    if(guest&(sync|dsync))native|=O_SYNC;
#undef MAP
    return 0;
}
int bridge_open(const char* path,int flags,...) {
    int native=0;int invalid=open_flags(flags,native);if(invalid)return reject(invalid);
    mode_t mode=0;
    if(flags&00000100){va_list a;va_start(a,flags);mode=va_arg(a,unsigned int);va_end(a);}
    Error e;std::string p;if(!cordial::guest_path(path,p)){cordial::asset_io::opened("open-path",path,-1,errno);return e.finish(-1);}
    // PS4 SaveData rejects owner-only modes. The mounted volume belongs to this title.
#ifdef CORDIAL_ORBIS
    if((native&O_CREAT) && cordial::save_cache::contains(p))mode=0666;
#endif
    int fd=cordial::save_cache::target(p)?cordial::save_cache::open_scratch(p,native,mode): ::open(p.c_str(),native,mode);
    cordial::note_system_path_op("open",p,fd,fd<0?errno:0,__builtin_return_address(0));
    cordial::asset_io::opened("open",p.c_str(),fd,fd<0?errno:0);
    auto traced_result=e.finish(fd);if(traced_result>=0 && (native&O_ACCMODE)!=O_RDONLY)cordial::remember_player_log(p);cordial::app_start_result("open",traced_result<0?*cordial_guest_errno():0,traced_result>=0,__builtin_return_address(0));cordial::file_event("open",-1,0,traced_result,__builtin_return_address(0));return traced_result;
}
int bridge___open_2(const char* path,int flags) {
    // Android O_TMPFILE includes O_DIRECTORY; a directory alone needs no mode.
    constexpr int create=00000100,tmpfile=020000000|00200000;
    if((flags&create)||(flags&tmpfile)==tmpfile)std::abort();
    return bridge_open(path,flags);
}
int bridge_access(const char* path,int mode){
    static_assert(F_OK==0&&R_OK==4&&W_OK==2&&X_OK==1,"Android access modes");
    if(mode&~7)return reject(22);
    if(!path)return reject(14);
    Error e;std::string p;if(!cordial::guest_path(path,p))return e.finish(-1);
    int rc=::access(p.c_str(),mode);
    cordial::note_system_path_op("access",p,rc,rc<0?errno:0,__builtin_return_address(0));
    return e.finish(rc);
}
char* bridge_getcwd(char* buffer,size_t size) {
    Error e;
    if(buffer&&!size){reject(22);return nullptr;}
    std::string directory;
    if(!cordial::guest_directory(directory)){e.finish(-1);return nullptr;}
    const size_t needed=directory.size()+1;
    if(size&&size<needed){reject(34);return nullptr;}
    if(!buffer){buffer=static_cast<char*>(std::malloc(size?size:needed));if(!buffer){reject(12);return nullptr;}}
    std::memcpy(buffer,directory.c_str(),needed);return buffer;
}
int bridge_fcntl(int fd,int command,...) {
    if(command>=5&&command<=7){
        struct GuestLock {int16_t type,whence;int32_t pad;int64_t start,length;int32_t pid,tail;};
        static_assert(sizeof(GuestLock)==32&&offsetof(GuestLock,start)==8,"Android x86-64 flock");
        va_list args;va_start(args,command);void* pointer=va_arg(args,void*);va_end(args);
        if(!pointer)return reject(14);
        GuestLock input;std::memcpy(&input,pointer,sizeof(input));
        if(input.type<0||input.type>2||input.whence<0||input.whence>2)return reject(22);
        struct flock native{};native.l_type=input.type==0?F_RDLCK:input.type==1?F_WRLCK:F_UNLCK;
        native.l_whence=input.whence;native.l_start=input.start;native.l_len=input.length;native.l_pid=input.pid;
        Error error;int result=error.finish(cordial_loader_fcntl(fd,command==5?F_GETLK:command==6?F_SETLK:F_SETLKW,&native));
#ifdef CORDIAL_ORBIS
        if(result<0 && errno!=EAGAIN && errno!=EACCES){
            static std::atomic<unsigned> lock_errors{0};
            unsigned ev=lock_errors.fetch_add(1,std::memory_order_relaxed)+1;
            if(ev<=8 && cordial::save_cache::report)
                std::fprintf(cordial::save_cache::report,"FILE_LOCK_ERROR event=%u cmd=%d errno=%d\n",ev,command,errno);
        }
#endif
        if(result==0&&command==5){input.type=native.l_type==F_RDLCK?0:native.l_type==F_WRLCK?1:2;input.whence=native.l_whence;input.start=native.l_start;input.length=native.l_len;input.pid=native.l_pid;std::memcpy(pointer,&input,sizeof(input));}
        return result;
    }
    int argument=0;
    if(command==2||command==4){va_list args;va_start(args,command);argument=va_arg(args,int);va_end(args);}
    else if(command!=1&&command!=3)return reject(95);
    int managed_result;
    if(cordial_epoll_status(fd,command,argument,&managed_result))return managed_result;
    if(cordial::events::fcntl(fd,command,argument,managed_result))return managed_result;
    static_assert(F_GETFD==1&&F_SETFD==2&&F_GETFL==3&&F_SETFL==4&&FD_CLOEXEC==1,"fcntl command ABI");
    if(command==2&&(argument&~1))return reject(22);
    if(command==4){
        // Linux ignores access/creation/sync bits in F_SETFL. Only the supported
        // mutable flags are sent to the native call; reject other requests.
        constexpr int ignored=3|00000100|00000200|00000400|00001000|00010000|00100000|00200000|00400000|02000000|04000000;
        if(argument&~(ignored|00002000|00004000))return reject(95);
        argument=((argument&00002000)?O_APPEND:0)|((argument&00004000)?O_NONBLOCK:0);
    }
    Error error;
    if(command==4){
        int current=cordial_loader_fcntl(fd,F_GETFL);
        if(current<0)return error.finish(current);
        argument=(current&~(O_APPEND|O_NONBLOCK))|argument;
    }
    int result=error.finish(cordial_loader_fcntl(fd,command,argument));
    if(result<0||command!=3)return result;
    int flags=result&3;
#if defined(__linux__)
    // glibc x86-64 defines O_LARGEFILE as zero, but Linux F_GETFL reports it.
    constexpr int large_status=00100000;
#else
    constexpr int large_status=O_LARGEFILE;
#endif
    constexpr int known=large_status|3|O_APPEND|O_NONBLOCK|O_SYNC|O_ASYNC|O_DIRECT|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_CREAT|O_EXCL|O_TRUNC|O_NOCTTY|O_LARGEFILE;
    if(result&~known)return reject(95);
    if(result&O_APPEND)flags|=00002000;
    if(result&O_NONBLOCK)flags|=00004000;
    if((result&O_SYNC)==O_SYNC)flags|=04010000;
    else if(O_DSYNC&&(result&O_DSYNC))flags|=00010000;
    if(result&O_ASYNC)flags|=00020000;
    if(result&O_DIRECT)flags|=00040000;
    if(result&O_DIRECTORY)flags|=00200000;
    if(result&O_NOFOLLOW)flags|=00400000;
    if(result&large_status)flags|=00100000;
    return flags;
}
int bridge_fchown(int fd,uid_t owner,gid_t group) {
    if(cordial::events::owns(fd)||cordial_timer_owned(fd))return reject(95);
    static_assert(sizeof(uid_t)==4&&sizeof(gid_t)==4,"Android ownership argument ABI");
    // The pinned Orbis SDK returns ENOSYS. Keep that real failure observable;
    // do not claim success or maintain ownership disconnected from the filesystem.
    Error error;return error.finish(::fchown(fd,owner,group));
}
int bridge_fchmod(int fd,mode_t mode) {
    if(cordial::events::owns(fd)||cordial_timer_owned(fd))return reject(95);
    static_assert(sizeof(mode_t)==4&&S_IRWXU==0700&&S_IRWXG==070&&S_IRWXO==07&&S_ISUID==04000&&S_ISGID==02000&&S_ISVTX==01000,"permission mode ABI");
    Error error;
#ifdef CORDIAL_ORBIS
    const int result=sceKernelFchmod(fd,mode&07777);
    if(result<0){*cordial_guest_errno()=cordial::guest_error(result);return -1;}
    return result;
#else
    return error.finish(::fchmod(fd,mode&07777));
#endif
}
int bridge_chmod(const char* path,mode_t mode) {
    Error error;std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.finish(-1);
#ifdef CORDIAL_ORBIS
    const int result=sceKernelChmod(absolute.c_str(),mode&07777);
    if(result<0){*cordial_guest_errno()=cordial::guest_error(result);return -1;}
    return result;
#else
    return error.finish(::chmod(absolute.c_str(),mode&07777));
#endif
}
int bridge_pipe(int* output){
    Error preserve;if(!output)return reject(14);
    static_assert(sizeof(int)==4,"Android pipe descriptor ABI");
    int pair[2]={-1,-1};
#ifdef CORDIAL_ORBIS
    int* cell=vector_kernel_errno();if(!cell)return reject(38);
    int saved=*cell;*cell=0;int result=::pipe(pair);int error=*cell;*cell=saved;
    cordial::surface_trace("pipe",pair[0],pair[1],result<0?-long(error):result,__builtin_return_address(0));
    if(result<0)return reject(cordial::guest_error(error?error:EIO,false));
    if(pair[0]<0 || pair[1]<0 || pair[0]==pair[1])return reject(5);
#else
    int result=preserve.finish(::pipe(pair));if(result<0)return -1;
#endif
    // Publish both descriptors only after creation succeeds.
    std::memcpy(output,pair,sizeof(pair));return 0;
}
int bridge_close(int fd){int result;if(cordial::events::close(fd,result))return result;Error e;cordial::save_cache::forget(fd);cordial::net::forget_message_error(fd);cordial::asset_io::forget(fd);auto traced_result=e.finish(::close(fd));cordial::file_event("close",fd,0,traced_result,__builtin_return_address(0));return traced_result;}
ssize_t bridge_read(int fd,void* p,size_t n){if(n>SSIZE_MAX)return reject(22);if(cordial_epoll_owned(fd))return reject(22);if(cordial_timer_owned(fd))return cordial_timer_read(fd,p,n);ssize_t result;if(cordial::events::read(fd,p,n,result))return result;Error e;if(int pending=cordial::net::take_message_error(fd))return reject(pending);cordial::surface_trace("read",fd,n,0,__builtin_return_address(0));auto actual=::read(fd,p,n);
    if(actual>0)cordial::asset_io::first_read(fd,p,actual);
    cordial::asset_io::read_result("read",fd,n,actual,actual<0?errno:0);
    auto traced_result=e.finish(actual);cordial::surface_trace("read-return",fd,n,traced_result,__builtin_return_address(0));cordial::file_event("read",fd,n,traced_result,__builtin_return_address(0));return traced_result;}
ssize_t bridge_write(int fd,const void* p,size_t n){if(n>SSIZE_MAX)return reject(22);if(cordial_epoll_owned(fd)||cordial_timer_owned(fd))return reject(22);ssize_t result;if(cordial::events::write(fd,p,n,result))return result;Error e;cordial::surface_trace("write",fd,n,0,__builtin_return_address(0));auto result_written=e.finish(::write(fd,p,n));cordial::surface_trace("write-return",fd,n,result_written,__builtin_return_address(0));return result_written;}
ssize_t bridge_writev(int fd,const void* vectors,int count){
    Error preserve;
    static_assert(sizeof(iovec)==16 && offsetof(iovec,iov_len)==8,"Android/native iovec layout");
    if(count<0 || count>1024)return reject(22);
    if(count && !vectors)return reject(14);
    try{
        std::vector<iovec> native(count);size_t total=0;
        for(int i=0;i<count;++i){
            std::memcpy(&native[i],static_cast<const unsigned char*>(vectors)+16*i,16);
            if(native[i].iov_len>size_t(SSIZE_MAX)-total)return reject(22);
            if(native[i].iov_len && !native[i].iov_base)return reject(14);
            total+=native[i].iov_len;
        }
        if(cordial_epoll_owned(fd)||cordial_timer_owned(fd))return count?reject(22):0;
        if(cordial::events::owns(fd)){
            // Linux's legacy eventfd write callback receives each vector, not a
            // concatenated record. Preserve a successful prefix on later error.
            ssize_t completed=0;int saved_guest=*cordial_guest_errno();
            for(const auto& entry:native){
                ssize_t result=0;
                if(!cordial::events::write(fd,entry.iov_base,entry.iov_len,result))result=reject(9);
                if(result<0){if(completed){*cordial_guest_errno()=saved_guest;return completed;}return -1;}
                completed+=result;if(size_t(result)<entry.iov_len)break;
            }
            return completed;
        }
#ifdef CORDIAL_ORBIS
        int* cell=vector_kernel_errno();if(!cell)return reject(38);
        int saved=*cell;*cell=0;
        ssize_t result=::writev(fd,native.data(),count);
        int error=*cell;*cell=saved;
        if(result<0)return reject(cordial::guest_error(error?error:EIO,false));
        return result;
#else
        return preserve.finish(::writev(fd,native.data(),count));
#endif
    }catch(const std::bad_alloc&){return reject(12);}
}
off_t bridge_lseek(int fd,off_t offset,int whence){if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd))return whence>=0&&whence<=4?0:reject(22);if(whence<0||whence>2)return reject(22);Error e;auto traced_result=e.finish(::lseek(fd,offset,whence));cordial::file_event("lseek",fd,0,traced_result,__builtin_return_address(0));return traced_result;}
ssize_t bridge___read_chk(int fd,void* buffer,size_t count,size_t available){
    if(count>SSIZE_MAX||count>available)std::abort();
    return bridge_read(fd,buffer,count);
}
ssize_t bridge___write_chk(int fd,const void* buffer,size_t count,size_t available){
    if(count>SSIZE_MAX||count>available)std::abort();
    return bridge_write(fd,buffer,count);
}
ssize_t bridge_pread(int fd,void* p,size_t n,off_t at){if(at<0||n>SSIZE_MAX)return reject(22);if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd))return reject(29);Error e;auto actual=::pread(fd,p,n,at);
    if(actual>0)cordial::asset_io::first_read(fd,p,actual);
    cordial::asset_io::read_result("pread",fd,n,actual,actual<0?errno:0,at);
    auto traced_result=e.finish(actual);cordial::file_event("pread",fd,n,traced_result,__builtin_return_address(0));return traced_result;}
ssize_t bridge___pread_chk(int fd, void* buffer, size_t count, off_t offset, size_t available) {
    if (count > SSIZE_MAX || count > available) std::abort();
    return bridge_pread(fd, buffer, count, offset);
}
ssize_t bridge_pwrite(int fd,const void* p,size_t n,off_t at){if(at<0||n>SSIZE_MAX)return reject(22);if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd))return reject(29);Error e;return e.finish(::pwrite(fd,p,n,at));}
int bridge_posix_fallocate(int fd, off_t offset, off_t length) {
    // Unlike ordinary descriptor calls this returns Android errno directly,
    // without touching either errno cell. SDK libc currently returns -1/ENOSYS.
    if (offset < 0 || length <= 0) return 22;
    if (offset > INT64_MAX - length) return 27;
    if (fd < 0) return 9;
    if (cordial::events::owns(fd) || cordial_epoll_owned(fd) || cordial_timer_owned(fd)) return 95;
    Error preserve;
    int result = ::posix_fallocate(fd, offset, length);
    int error=result ? cordial::guest_error(result < 0 ? (errno ? errno : EIO) : result, false) : 0;
#ifdef CORDIAL_ORBIS
    if(error==38)error=cordial::save_cache::allocate_fresh(fd,offset,length,error);
    if(error){
        static std::atomic<unsigned> rejected{0};
        unsigned event=rejected.fetch_add(1,std::memory_order_relaxed)+1;
        if(event<=16 || !(event&(event-1)))std::fprintf(stderr,"BOUNDARY posix_fallocate rejected event=%u bytes=%lld offset=%lld errno=%d\n",event,(long long)length,(long long)offset,error);
    }
#endif
    return error;
}
int bridge_ftruncate(int fd,off_t length){
    if(length<0||cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd))return reject(22);
    Error e;int rc=::ftruncate(fd,length);
#ifdef CORDIAL_ORBIS
    if(rc<0){static std::atomic<unsigned> n{0};unsigned ev=n.fetch_add(1,std::memory_order_relaxed)+1;if(ev<=16&&cordial::save_cache::report)std::fprintf(cordial::save_cache::report,"STORAGE_IO_ERR op=ftruncate errno=%d\n",errno);}
#endif
    return e.finish(rc);
}
int bridge_fsync(int fd){
    if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd))return reject(22);
    Error e;int rc=::fsync(fd);
#ifdef CORDIAL_ORBIS
    if(rc<0){static std::atomic<unsigned> n{0};unsigned ev=n.fetch_add(1,std::memory_order_relaxed)+1;if(ev<=16&&cordial::save_cache::report)std::fprintf(cordial::save_cache::report,"STORAGE_IO_ERR op=fsync errno=%d\n",errno);}
#endif
    return e.finish(rc);
}
ssize_t bridge_readlink(const char* path,char* buffer,size_t size) {
    if(!size||size>SSIZE_MAX)return reject(22);
    if(!buffer)return reject(14);
    Error error;std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.finish(-1);
#ifdef CORDIAL_ORBIS
    if(absolute=="/proc/self/exe") {
        // The application contract matches the Bionic loader's executable path.
        // This is an explicit virtual proc entry, not native symlink support.
        constexpr char executable[]="/app0/eboot.bin";
        struct stat info{};
        if(cordial_loader_stat(executable,&info)<0){cordial::note_system_path_op("readlink",absolute,-1,errno,__builtin_return_address(0));return error.finish(-1);}
        if(!S_ISREG(info.st_mode)){cordial::note_system_path_op("readlink",absolute,-1,EIO,__builtin_return_address(0));return reject(5);}
        size_t count=size<sizeof(executable)-1?size:sizeof(executable)-1;
        std::memcpy(buffer,executable,count);
        cordial::note_system_path_op("readlink",absolute,static_cast<long>(count),0,__builtin_return_address(0));
        return static_cast<ssize_t>(count);
    }
#endif
    ssize_t rc=::readlink(absolute.c_str(),buffer,size);
    cordial::note_system_path_op("readlink",absolute,rc,rc<0?errno:0,__builtin_return_address(0));
    return error.finish(rc);
}
ssize_t bridge___readlink_chk(const char* path,char* buffer,size_t count,size_t available){
    if(count>SSIZE_MAX||count>available)std::abort();
    return bridge_readlink(path,buffer,count);
}
int bridge_remove(const char* path){
    Error error;std::string absolute;
    if(!cordial::guest_path(path,absolute))return error.finish(-1);
    int result=::unlink(absolute.c_str());
    if(result==0)return 0;
    const int unlink_error=errno;
    // Orbis unlink reports EPERM for directories, whereas Linux uses EISDIR.
    // Confirm without following links before retrying: EPERM on an ordinary
    // file must retain its original meaning, and rmdir must never target a link.
    if(unlink_error==EISDIR||unlink_error==EPERM){
        struct stat metadata{};
        if(cordial_loader_lstat(absolute.c_str(),&metadata)==0&&S_ISDIR(metadata.st_mode))
            return error.finish(::rmdir(absolute.c_str()));
    }
    errno=unlink_error;return error.finish(result);
}
int bridge_unlink(const char* path){Error e;std::string p;if(!cordial::guest_path(path,p))return e.finish(-1);return e.finish(::unlink(p.c_str()));}
int bridge_rename(const char* from,const char* to){Error e;std::string a,b;if(!cordial::guest_path(from,a)||!cordial::guest_path(to,b))return e.finish(-1);int result=::rename(a.c_str(),b.c_str());
    cordial::asset_io::mutation("rename",a.c_str(),b.c_str(),result);return e.finish(result);}
int bridge_mkdir(const char* path,mode_t mode){Error e;std::string p;if(!cordial::guest_path(path,p))return e.finish(-1);
#ifdef CORDIAL_ORBIS
    if(cordial::save_cache::contains(p))mode=0777;
#endif
    int result=::mkdir(p.c_str(),mode);
    cordial::asset_io::mutation("mkdir",p.c_str(),nullptr,result);return e.finish(result);}
int bridge_rmdir(const char* path){Error e;std::string p;if(!cordial::guest_path(path,p))return e.finish(-1);return e.finish(::rmdir(p.c_str()));}
}
namespace cordial {
Symbols descriptor_symbols(){return {
#define FD(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
    FD(fchown) FD(fchmod) FD(chmod) FD(fcntl) FD(getcwd) FD(open) FD(__open_2) FD(access) FD(close) FD(read) FD(write) FD(__read_chk) FD(__write_chk) FD(lseek) FD(pread) FD(pwrite)
    FD(__pread_chk)
    {"pread64",reinterpret_cast<void*>(&bridge_pread)},
    FD(writev) FD(pipe)
    FD(posix_fallocate)
    {"posix_fallocate64",reinterpret_cast<void*>(&bridge_posix_fallocate)},
    FD(remove) FD(readlink) FD(__readlink_chk) FD(ftruncate) FD(fsync) FD(unlink) FD(rename) FD(mkdir) FD(rmdir)
#undef FD
};}
}
