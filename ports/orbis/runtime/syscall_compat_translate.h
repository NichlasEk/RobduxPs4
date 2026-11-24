#ifndef CORDIAL_ORBIS_SYSCALL_COMPAT_TRANSLATE_H
#define CORDIAL_ORBIS_SYSCALL_COMPAT_TRANSLATE_H

#include "syscall_compat_policy.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    CORDIAL_LINUX_SYS_READ = 0,
    CORDIAL_LINUX_SYS_CLOSE = 3,
    CORDIAL_LINUX_SYS_LSEEK = 8,
    CORDIAL_LINUX_SYS_FSTATFS = 138,
    CORDIAL_LINUX_SYS_OPENAT = 257,
};

typedef struct CordialSyscallCompatResourceOps {
    int (*openat)(void *context, int process_id, int64_t directory_fd,
                  uintptr_t path, int flags, uint32_t mode,
                  uint64_t *resource);
    int (*read)(void *context, uint64_t resource, uintptr_t output,
                size_t length, int64_t *result);
    int (*fstatfs)(void *context, uint64_t resource, uintptr_t output);
    int (*lseek)(void *context, uint64_t resource, int64_t offset, int whence,
                 int64_t *result);
    int (*close)(void *context, uint64_t resource);
} CordialSyscallCompatResourceOps;

typedef struct CordialSyscallCompatDescriptor {
    int active;
    int process_id;
    uint64_t process_token;
    int linux_fd;
    uint64_t resource;
} CordialSyscallCompatDescriptor;

typedef struct CordialSyscallCompatTranslator {
    CordialSyscallCompatResourceOps operations;
    void *operation_context;
    int next_fd;
    CordialSyscallCompatDescriptor descriptors[8];
} CordialSyscallCompatTranslator;

void cordial_syscall_compat_translator_init(
    CordialSyscallCompatTranslator *translator,
    const CordialSyscallCompatResourceOps *operations,
    void *operation_context);

void cordial_syscall_compat_translator_remove_process(
    CordialSyscallCompatTranslator *translator,
    int process_id,
    uint64_t process_token);

int cordial_syscall_compat_translate(
    void *context,
    const CordialSyscallCompatRequest *request,
    CordialSyscallCompatReply *reply);

#ifdef __cplusplus
}
#endif

#endif
