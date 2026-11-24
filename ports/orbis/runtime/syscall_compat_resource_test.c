#include "syscall_compat_resource.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef struct MemoryFixture {
    int process_id;
} MemoryFixture;

static int memory_read(void *opaque, int process_id, uintptr_t source,
                       void *destination, size_t length) {
    MemoryFixture *fixture = opaque;
    assert(process_id == fixture->process_id);
    memcpy(destination, (const void *)source, length);
    return 0;
}

static int memory_write(void *opaque, int process_id, uintptr_t destination,
                        const void *source, size_t length) {
    MemoryFixture *fixture = opaque;
    assert(process_id == fixture->process_id);
    memcpy((void *)destination, source, length);
    return 0;
}

int main(void) {
    static const char path[CORDIAL_SYSCALL_COMPAT_RESOURCE_MAX_PATH] =
        "/robdux/bridge/resource";
    static const unsigned char contents[] = "actual fixture bytes\n";
    MemoryFixture memory_fixture = {42};
    CordialSyscallCompatMemoryOps memory = {memory_read, memory_write};
    CordialSyscallCompatResource resource;
    cordial_syscall_compat_resource_init(
        &resource, &memory, &memory_fixture, path, contents,
        sizeof(contents) - 1);
    CordialSyscallCompatResourceOps operations =
        cordial_syscall_compat_resource_operations();

    uint64_t identifier = 0;
    assert(operations.openat(&resource, 42, -100, (uintptr_t)path, 0, 0,
                             &identifier) == 0);
    assert(identifier != 0);

    CordialLinuxStatfs information;
    memset(&information, 0xff, sizeof(information));
    assert(operations.fstatfs(&resource, identifier, (uintptr_t)&information) ==
           0);
    assert(information.type == CORDIAL_SYSCALL_COMPAT_RESOURCE_MAGIC);
    assert(information.blocks == sizeof(contents) - 1);

    unsigned char output[sizeof(contents)] = {0};
    int64_t result = -1;
    assert(operations.read(&resource, identifier, (uintptr_t)output, 6,
                           &result) == 0);
    assert(result == 6 && memcmp(output, contents, 6) == 0);
    assert(operations.lseek(&resource, identifier, 0, 0, &result) == 0);
    assert(result == 0);
    memset(output, 0, sizeof(output));
    assert(operations.read(&resource, identifier, (uintptr_t)output,
                           sizeof(output), &result) == 0);
    assert(result == (int64_t)(sizeof(contents) - 1));
    assert(memcmp(output, contents, sizeof(contents) - 1) == 0);
    assert(operations.close(&resource, identifier) == 0);
    assert(operations.close(&resource, identifier) == EBADF);

    puts("syscall compat resource: real bytes and honest statfs passed");
    return 0;
}
