#pragma once
#include <cstdint>
#include <cstddef>
#include <sys/stat.h>
namespace cordial {
struct AndroidStat {
    uint64_t device,inode,links;
    uint32_t mode,uid,gid,pad;
    uint64_t rdevice;
    int64_t size,block_size,blocks;
    struct {int64_t seconds,nanoseconds;} access,modification,change;
    int64_t reserved[3];
};
static_assert(sizeof(AndroidStat)==144&&alignof(AndroidStat)==8,"Android x86-64 stat size/alignment");
static_assert(offsetof(AndroidStat,mode)==24&&offsetof(AndroidStat,size)==48&&offsetof(AndroidStat,access)==72&&offsetof(AndroidStat,reserved)==120,"Android stat offsets");
AndroidStat android_stat(const struct stat& native);
}

namespace cordial {
struct AndroidStatvfs {
    uint64_t bsize,frsize,blocks,bfree,bavail,files,ffree,favail,fsid,flags,namemax;
    uint32_t reserved[6];
};
struct BsdFsPrefix {
    uint32_t version,type;
    uint64_t flags,bsize,iosize,blocks,bfree;
    int64_t bavail;
    uint64_t files;
    int64_t ffree;
    uint64_t counters[4],spare[10];
    uint32_t namemax,owner,fsid[2];
};
static_assert(sizeof(AndroidStatvfs)==112 && offsetof(AndroidStatvfs,reserved)==88,"Android statvfs ABI");
static_assert(sizeof(BsdFsPrefix)==200 && offsetof(BsdFsPrefix,namemax)==184 && offsetof(BsdFsPrefix,fsid)==192,"BSD statfs prefix ABI");
int android_statvfs(const BsdFsPrefix&,AndroidStatvfs&);
}
