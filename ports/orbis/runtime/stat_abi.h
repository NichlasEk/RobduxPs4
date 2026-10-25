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
