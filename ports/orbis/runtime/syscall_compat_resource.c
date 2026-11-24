#include "syscall_compat_resource.h"

#include <errno.h>
#include <string.h>

_Static_assert(sizeof(CordialLinuxStatfs) == 120,
               "Linux x86-64 statfs layout changed");

static CordialSyscallCompatResourceHandle *find_handle(
    CordialSyscallCompatResource *resource, uint64_t identifier) {
    for (size_t index = 0; index < CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_OPEN;
         ++index) {
        if (resource->handles[index].active &&
            resource->handles[index].identifier == identifier) {
            return &resource->handles[index];
        }
    }
    return NULL;
}

static int resource_openat(void *opaque, int process_id, int64_t directory_fd,
                           uintptr_t path, int flags, uint32_t mode,
                           uint64_t *identifier) {
    CordialSyscallCompatResource *resource = opaque;
    if (resource == NULL || identifier == NULL || resource->memory.read == NULL ||
        resource->path == NULL || resource->data == NULL || process_id <= 0 ||
        directory_fd != -100 || flags != 0 || mode != 0) {
        return EINVAL;
    }

    char observed[CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_PATH] = {0};
    if (resource->memory.read(resource->memory_context, process_id, path,
                              observed, sizeof(observed)) != 0) {
        return EFAULT;
    }
    if (observed[sizeof(observed) - 1] != '\0' ||
        strcmp(observed, resource->path) != 0) {
        return ENOENT;
    }

    for (size_t index = 0; index < CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_OPEN;
         ++index) {
        CordialSyscallCompatResourceHandle *handle = &resource->handles[index];
        if (!handle->active) {
            handle->active = 1;
            handle->process_id = process_id;
            handle->identifier = resource->next_identifier++;
            handle->offset = 0;
            *identifier = handle->identifier;
            return 0;
        }
    }
    return EMFILE;
}

static int resource_read(void *opaque, uint64_t identifier, uintptr_t output,
                         size_t length, int64_t *result) {
    CordialSyscallCompatResource *resource = opaque;
    CordialSyscallCompatResourceHandle *handle =
        resource == NULL ? NULL : find_handle(resource, identifier);
    if (handle == NULL || result == NULL || resource->memory.write == NULL) {
        return EBADF;
    }
    const size_t remaining = resource->length - handle->offset;
    const size_t amount = length < remaining ? length : remaining;
    if (amount != 0 &&
        resource->memory.write(resource->memory_context, handle->process_id,
                               output, resource->data + handle->offset,
                               amount) != 0) {
        return EFAULT;
    }
    handle->offset += amount;
    *result = (int64_t)amount;
    return 0;
}

static int resource_fstatfs(void *opaque, uint64_t identifier,
                            uintptr_t output) {
    CordialSyscallCompatResource *resource = opaque;
    CordialSyscallCompatResourceHandle *handle =
        resource == NULL ? NULL : find_handle(resource, identifier);
    if (handle == NULL || resource->memory.write == NULL) {
        return EBADF;
    }
    CordialLinuxStatfs information = {0};
    information.type = CORDIAL_SYSCALL_COMPAT_RESOURCE_MAGIC;
    information.block_size = 1;
    information.blocks = resource->length;
    information.files = 1;
    information.name_length = CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_PATH - 1;
    information.fragment_size = 1;
    return resource->memory.write(resource->memory_context, handle->process_id,
                                  output, &information, sizeof(information)) == 0
               ? 0
               : EFAULT;
}

static int resource_lseek(void *opaque, uint64_t identifier, int64_t offset,
                          int whence, int64_t *result) {
    CordialSyscallCompatResource *resource = opaque;
    CordialSyscallCompatResourceHandle *handle =
        resource == NULL ? NULL : find_handle(resource, identifier);
    if (handle == NULL || result == NULL) {
        return EBADF;
    }
    int64_t base = 0;
    if (whence == 1) {
        base = (int64_t)handle->offset;
    } else if (whence == 2) {
        base = (int64_t)resource->length;
    } else if (whence != 0) {
        return EINVAL;
    }
    if (offset < -base || offset > (int64_t)resource->length - base) {
        return EINVAL;
    }
    handle->offset = (size_t)(base + offset);
    *result = (int64_t)handle->offset;
    return 0;
}

static int resource_close(void *opaque, uint64_t identifier) {
    CordialSyscallCompatResource *resource = opaque;
    CordialSyscallCompatResourceHandle *handle =
        resource == NULL ? NULL : find_handle(resource, identifier);
    if (handle == NULL) {
        return EBADF;
    }
    memset(handle, 0, sizeof(*handle));
    return 0;
}

void cordial_syscall_compat_resource_init(
    CordialSyscallCompatResource *resource,
    const CordialSyscallCompatMemoryOps *memory,
    void *memory_context,
    const char *path,
    const void *data,
    size_t length) {
    if (resource == NULL) {
        return;
    }
    memset(resource, 0, sizeof(*resource));
    if (memory != NULL) {
        resource->memory = *memory;
    }
    resource->memory_context = memory_context;
    resource->path = path;
    resource->data = data;
    resource->length = length;
    resource->next_identifier = 1;
}

CordialSyscallCompatResourceOps cordial_syscall_compat_resource_operations(void) {
    CordialSyscallCompatResourceOps operations = {
        resource_openat, resource_read, resource_fstatfs,
        resource_lseek, resource_close};
    return operations;
}
