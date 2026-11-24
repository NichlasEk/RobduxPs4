#ifndef CORDIAL_ORBIS_SYSCALL_COMPAT_RESOURCE_H
#define CORDIAL_ORBIS_SYSCALL_COMPAT_RESOURCE_H

#include "syscall_compat_translate.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    CORDIAL_SYSCALL_COMPAT_RESOURCE_MAGIC = 0x52424458,
    CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_PATH = 64,
    CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_OPEN = 8,
};

typedef struct CordialLinuxStatfs {
    int64_t type;
    int64_t block_size;
    uint64_t blocks;
    uint64_t blocks_free;
    uint64_t blocks_available;
    uint64_t files;
    uint64_t files_free;
    int32_t filesystem_id[2];
    int64_t name_length;
    int64_t fragment_size;
    int64_t flags;
    int64_t spare[4];
} CordialLinuxStatfs;

typedef struct CordialSyscallCompatMemoryOps {
    int (*read)(void *context, int process_id, uintptr_t source,
                void *destination, size_t length);
    int (*write)(void *context, int process_id, uintptr_t destination,
                 const void *source, size_t length);
} CordialSyscallCompatMemoryOps;

typedef struct CordialSyscallCompatResourceHandle {
    int active;
    int process_id;
    uint64_t identifier;
    size_t offset;
} CordialSyscallCompatResourceHandle;

typedef struct CordialSyscallCompatResource {
    CordialSyscallCompatMemoryOps memory;
    void *memory_context;
    const char *path;
    const unsigned char *data;
    size_t length;
    uint64_t next_identifier;
    CordialSyscallCompatResourceHandle
        handles[CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_OPEN];
} CordialSyscallCompatResource;

void cordial_syscall_compat_resource_init(
    CordialSyscallCompatResource *resource,
    const CordialSyscallCompatMemoryOps *memory,
    void *memory_context,
    const char *path,
    const void *data,
    size_t length);

CordialSyscallCompatResourceOps cordial_syscall_compat_resource_operations(void);

#ifdef __cplusplus
}
#endif

#endif
