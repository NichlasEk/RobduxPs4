#include "io.h"
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>

/* The installed SDK's mode_t is 32-bit, but Orbis stat uses a 16-bit mode.
 * Passing its struct stat directly shifts st_size from byte 72 to byte 80.
 * Layout cross-checked against shadPS4 e3ce810's kernel/file_system.h; the
 * physical-console gate is still required. Keep the kernel ABI at this edge. */
struct kernel_stat {
    uint32_t device, inode;
    uint16_t mode, links;
    uint32_t uid, gid, rdevice;
    struct timespec access, modification, change;
    int64_t size, blocks;
    uint32_t block_size, flags, generation;
    int32_t spare;
    struct timespec birth;
};
_Static_assert(sizeof(struct timespec) == 16, "Orbis timespec ABI");
_Static_assert(offsetof(struct kernel_stat, size) == 72, "Orbis stat size offset");
_Static_assert(sizeof(struct kernel_stat) == 120, "Orbis stat ABI");

static int posix_result(int32_t result) {
    if (result >= 0) return result;
    /* Kernel errno results are 0x80020000 | BSD errno. Unknown result domains
     * remain failures rather than being mistaken for a usable descriptor. */
    errno = ((uint32_t)result & 0xffff0000u) == 0x80020000u
        ? (int)((uint32_t)result & 0xffffu) : EIO;
    return -1;
}
static void copy_kernel_stat(struct stat *value, const struct kernel_stat *native) {
    memset(value, 0, sizeof(*value));
    value->st_dev = native->device;
    value->st_ino = native->inode;
    value->st_mode = native->mode;
    value->st_nlink = native->links;
    value->st_uid = native->uid;
    value->st_gid = native->gid;
    value->st_rdev = native->rdevice;
    value->st_atim = native->access;
    value->st_mtim = native->modification;
    value->st_ctim = native->change;
    value->st_size = native->size;
    value->st_blocks = native->blocks;
    value->st_blksize = native->block_size;
    value->st_flags = native->flags;
    value->st_gen = native->generation;
    value->st_birthtim = native->birth;
}

#endif

int cordial_loader_fstat(int fd, struct stat *value) {
#ifdef CORDIAL_ORBIS
    if (!value) { errno = EFAULT; return -1; }
    struct kernel_stat native = {0};
    int result = posix_result(sceKernelFstat(fd, (OrbisKernelStat *)&native));
    if (result) return result;
    copy_kernel_stat(value, &native);
    return 0;
#else
    return fstat(fd, value);
#endif
}

int cordial_loader_stat(const char *path, struct stat *value) {
#ifdef CORDIAL_ORBIS
    if (!path || !value) { errno = EFAULT; return -1; }
    struct kernel_stat native = {0};
    int result = posix_result(sceKernelStat(path, (OrbisKernelStat *)&native));
    if (result) return result;
    copy_kernel_stat(value, &native);
    return 0;
#else
    return stat(path, value);
#endif
}

#ifdef CORDIAL_ORBIS
/* --wrap=lstat routes native SDK callers through the conversion below.
 * The weak __real_lstat reference must bind to libkernel, without extracting
 * musl's broken lstat.lo/fstatat.lo or exposing its 128-byte layout to kernel. */
extern int cordial_native_lstat(const char *, struct kernel_stat *)
    __asm__("__real_lstat") __attribute__((weak));
#endif
int cordial_loader_lstat(const char *path, struct stat *value) {
#ifdef CORDIAL_ORBIS
    if (!path || !value) { errno = EFAULT; return -1; }
    if (!cordial_native_lstat) { errno = ENOSYS; return -1; }
    struct kernel_stat native = {0};
    int result = cordial_native_lstat(path, &native);
    /* These are filesystem mount roots, so neither is itself a symlink.
     * PS4 rejects native lstat("/app0"); kernel stat supports the mount. */
    int packaged_asset = strcmp(path, "/app0/assets") == 0;
    if (strncmp(path, "/app0/assets/", 13) == 0) {
        /* Package construction rejects symlinks. Reject parent traversal so
         * this fallback stays inside that immutable resource tree. */
        const char *part = path + 13;
        packaged_asset = 1;
        while (*part) {
            const char *end = strchr(part, '/');
            size_t length = end ? (size_t)(end - part) : strlen(part);
            if (length == 2 && part[0] == '.' && part[1] == '.') {
                packaged_asset = 0;
                break;
            }
            if (!end) break;
            part = end + 1;
        }
    }
    if (result && (strcmp(path, "/") == 0 || strcmp(path, "/app0") == 0 || packaged_asset))
        return cordial_loader_stat(path, value);
    if (result) { if (result > 0) errno = EIO; return -1; }
    copy_kernel_stat(value, &native);
    return 0;
#else
    return lstat(path, value);
#endif
}

#ifdef CORDIAL_ORBIS
int __wrap_lstat(const char *path, struct stat *value) {
    return cordial_loader_lstat(path, value);
}
#endif

int cordial_loader_fcntl(int fd, int command, ...) {
    if(command==F_GETLK||command==F_SETLK||command==F_SETLKW){
        va_list args;va_start(args,command);struct flock* value=va_arg(args,struct flock*);va_end(args);
        if(!value){errno=EFAULT;return -1;}
#ifdef CORDIAL_ORBIS
        /* SDK musl flock is Linux-shaped; the kernel consumes the BSD layout. */
        struct kernel_lock {int64_t start,length;int32_t pid;int16_t type,whence;int32_t sysid;};
        _Static_assert(sizeof(struct kernel_lock)==32&&offsetof(struct kernel_lock,type)==20,"Orbis flock ABI");
        if(value->l_type!=F_RDLCK&&value->l_type!=F_WRLCK&&value->l_type!=F_UNLCK){errno=EINVAL;return -1;}
        struct kernel_lock lock={.start=value->l_start,.length=value->l_len,.pid=value->l_pid,
            .type=value->l_type==F_RDLCK?1:value->l_type==F_WRLCK?3:2,.whence=value->l_whence};
        int result=posix_result(sceKernelFcntl(fd,command==F_GETLK?11:command==F_SETLK?12:13,&lock));
        if(!result&&command==F_GETLK){value->l_start=lock.start;value->l_len=lock.length;value->l_pid=lock.pid;value->l_whence=lock.whence;value->l_type=lock.type==1?F_RDLCK:lock.type==3?F_WRLCK:F_UNLCK;}
        return result;
#else
        return fcntl(fd,command,value);
#endif
    }
    int argument = 0;
    switch (command) {
    case F_GETFD:
    case F_GETFL:
        break;
    case F_SETFD:
    case F_SETFL: {
        va_list args;
        va_start(args, command);
        argument = va_arg(args, int);
        va_end(args);
        break;
    }
    default:
        errno = ENOTSUP;
        return -1;
    }
#ifdef CORDIAL_ORBIS
    extern int cordial_native_descriptor_fcntl(int,int,int,int*);
    int network_result;
    if(cordial_native_descriptor_fcntl(fd,command,argument,&network_result))return network_result;
    return posix_result(sceKernelFcntl(fd, command, argument));
#else
    return fcntl(fd, command, argument);
#endif
}

void *cordial_loader_mmap(void *address, size_t length, int protection,
                         int flags, int fd, off_t offset) {
    const size_t page = 16384;
    if (!length || length > SIZE_MAX - (page - 1) || offset < 0 ||
        ((uint64_t)offset & (page - 1)) ||
        ((flags & MAP_FIXED) && ((uintptr_t)address & (page - 1))) ||
        !(flags & MAP_PRIVATE) ||
        (flags & ~(MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED)) ||
        (protection & ~(PROT_READ | PROT_WRITE | PROT_EXEC))) {
        errno = EINVAL;
        return MAP_FAILED;
    }
    size_t rounded = (length + page - 1) & ~(page - 1);
    if (flags & MAP_ANONYMOUS) {
        return mmap(address, rounded, protection, flags, fd, offset);
    }
    /* Orbis needs complete host pages. Eager copying avoids a short file map
     * whose zero-filled tail the ELF loader later writes beyond. This is only
     * the private loader mapping contract, not a general mmap replacement. */
    if (length > INT64_MAX || (uint64_t)offset > INT64_MAX - (uint64_t)length) {
        errno = EOVERFLOW;
        return MAP_FAILED;
    }
    void *mapped = mmap(address, rounded, PROT_READ | PROT_WRITE,
                        flags | MAP_ANONYMOUS, -1, 0);
    if (mapped == MAP_FAILED) return mapped;
    size_t done = 0;
    while (done < length) {
        ssize_t count = pread(fd, (char *)mapped + done, length - done, offset + done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            int saved = count < 0 ? errno : EIO;
            munmap(mapped, rounded);
            errno = saved;
            return MAP_FAILED;
        }
        done += (size_t)count;
    }
    if (mprotect(mapped, rounded, protection)) {
        int saved = errno;
        munmap(mapped, rounded);
        errno = saved;
        return MAP_FAILED;
    }
    return mapped;
}
