#include "app_start_trace.h"
#include "providers.h"
#include "paths.h"
#include "error.h"
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <mutex>
#include <new>
#ifdef CORDIAL_ORBIS
#include <dirent.h>
#else
#include <sys/syscall.h>
#endif
extern "C" int* cordial_guest_errno();
namespace {
struct Entry {
    uint64_t ino;
    int64_t offset;
    uint16_t length;
    uint8_t type;
    char name[256];
};
static_assert(sizeof(Entry)==280&&offsetof(Entry,name)==19,"Android x86-64 dirent ABI");
struct Stream {
    int fd;
    size_t position=0,end=0;
    int64_t cookie=0;
    std::mutex mutex;
    alignas(8) unsigned char buffer[8192];
    Entry entry{};
    explicit Stream(int descriptor):fd(descriptor){}
};
struct Error {
    int saved=errno;
    Error(){errno=0;}
    ~Error(){errno=saved;}
    void fail(){*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);}
};
Stream* directory_open(const char* path){
    Error error;
    std::string absolute;
    if(!cordial::guest_path(path,absolute)){error.fail();return nullptr;}
    int fd=::open(absolute.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    cordial::note_system_path_op("opendir",absolute,fd,fd<0?errno:0,__builtin_return_address(0));
    if(fd<0){error.fail();return nullptr;}
    auto* stream=new(std::nothrow) Stream(fd);
    if(!stream){::close(fd);errno=ENOMEM;error.fail();}
    return stream;
}
template<class T>T field(const unsigned char* p){T value;std::memcpy(&value,p,sizeof(value));return value;}
Entry* directory_read(Stream* stream){
    Error error;
    if(!stream){errno=EBADF;error.fail();return nullptr;}
    std::lock_guard<std::mutex> lock(stream->mutex);
    for(;;){
        if(stream->position==stream->end){
            ssize_t count;
            do {
#ifdef CORDIAL_ORBIS
                count=::getdents(stream->fd,reinterpret_cast<dirent*>(stream->buffer),sizeof(stream->buffer));
#else
                count=::syscall(SYS_getdents64,stream->fd,stream->buffer,sizeof(stream->buffer));
#endif
            }while(count<0&&errno==EINTR);
            if(count<0){error.fail();return nullptr;}
            if(!count)return nullptr; // EOF must leave Android errno untouched.
            if(size_t(count)>sizeof(stream->buffer)){errno=EIO;error.fail();return nullptr;}
            stream->position=0;stream->end=size_t(count);
        }
        const auto* p=stream->buffer+stream->position;
        size_t remaining=stream->end-stream->position;
#ifdef CORDIAL_ORBIS
        constexpr size_t name_offset=8,length_offset=4,type_offset=6;
#else
        constexpr size_t name_offset=19,length_offset=16,type_offset=18;
#endif
        if(remaining<name_offset+1){errno=EIO;error.fail();return nullptr;}
        const auto length=field<uint16_t>(p+length_offset);
        if(length<name_offset+1||length>remaining){errno=EIO;error.fail();return nullptr;}
        const auto* terminator=static_cast<const unsigned char*>(std::memchr(p+name_offset,0,length-name_offset));
        if(!terminator||terminator-(p+name_offset)>255){errno=EIO;error.fail();return nullptr;}
        const size_t namesize=terminator-(p+name_offset);
#ifdef CORDIAL_ORBIS
        if(namesize!=p[7]){errno=EIO;error.fail();return nullptr;}
        uint64_t ino=field<uint32_t>(p);
        // BSD records have no Linux seek cookie. These stream-local opaque
        // tokens are not native byte offsets; seekdir/telldir are not exported.
        int64_t cookie=++stream->cookie;
#else
        uint64_t ino=field<uint64_t>(p);
        int64_t cookie=field<int64_t>(p+8);
#endif
        stream->position+=length;
        if(!ino)continue; // BSD can expose unused directory slots.
        auto& entry=stream->entry;
        std::memset(&entry,0,sizeof(entry));
        entry.ino=ino;entry.offset=cookie;entry.type=p[type_offset];
        entry.length=uint16_t((offsetof(Entry,name)+namesize+1+7)&~size_t(7));
        std::memcpy(entry.name,p+name_offset,namesize+1);
        return &entry;
    }
}
int directory_close(Stream* stream){
    Error error;
    if(!stream){errno=EBADF;error.fail();return -1;}
    int result=::close(stream->fd);
    if(result<0)error.fail();
    delete stream;
    return result;
}
}
namespace cordial {
Symbols directory_symbols(){return {
    {"opendir",reinterpret_cast<void*>(&directory_open)},
    {"readdir",reinterpret_cast<void*>(&directory_read)},
    {"closedir",reinterpret_cast<void*>(&directory_close)}};}
}
