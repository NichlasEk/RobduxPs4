#include "syscall_compat_translate.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef struct ResourceFixture {
    int opens;
    int reads;
    int stats;
    int seeks;
    int closes;
} ResourceFixture;

static CordialSyscallCompatReply fixture_next(
    void *opaque, const CordialSyscallCompatRequest *request) {
    int *calls = opaque;
    (*calls)++;
    CordialSyscallCompatReply reply = {(int64_t)request->number, 0};
    return reply;
}

static int fixture_openat(void *opaque, int process_id, int64_t directory_fd,
                          uintptr_t path, int flags, uint32_t mode,
                          uint64_t *resource) {
    ResourceFixture *fixture = opaque;
    assert(process_id == 42 && directory_fd == -100 && path == 0x1234);
    assert(flags == 0 && mode == 0);
    fixture->opens++;
    *resource = 0xfeed;
    return 0;
}

static int fixture_read(void *opaque, uint64_t resource, uintptr_t output,
                        size_t length, int64_t *result) {
    ResourceFixture *fixture = opaque;
    assert(resource == 0xfeed && output == 0x2000 && length == 4096);
    fixture->reads++;
    *result = 17;
    return 0;
}

static int fixture_fstatfs(void *opaque, uint64_t resource, uintptr_t output) {
    ResourceFixture *fixture = opaque;
    assert(resource == 0xfeed && output == 0x3000);
    fixture->stats++;
    return 0;
}

static int fixture_lseek(void *opaque, uint64_t resource, int64_t offset,
                         int whence, int64_t *result) {
    ResourceFixture *fixture = opaque;
    assert(resource == 0xfeed && offset == 0 && whence == 0);
    fixture->seeks++;
    *result = 0;
    return 0;
}

static int fixture_close(void *opaque, uint64_t resource) {
    ResourceFixture *fixture = opaque;
    assert(resource == 0xfeed);
    fixture->closes++;
    return 0;
}

int main(void) {
    ResourceFixture fixture = {0};
    CordialSyscallCompatResourceOps operations = {
        fixture_openat, fixture_read, fixture_fstatfs,
        fixture_lseek, fixture_close};
    CordialSyscallCompatTranslator translator;
    CordialSyscallCompatPolicy policy;
    CordialSyscallCompatRequest request = {42, 0x55aa, 0, {0}};
    CordialSyscallCompatReply reply = {0, 0};
    cordial_syscall_compat_translator_init(&translator, &operations, &fixture);
    cordial_syscall_compat_policy_init(&policy, 0x09600011, 0x12340000);
    assert(cordial_syscall_compat_policy_activate(
        &policy, 0x09600011, 0x12340000, request.process_id,
        request.process_token));

    request.number = CORDIAL_LINUX_SYS_OPENAT;
    request.arguments[0] = (uint64_t)-100;
    request.arguments[1] = 0x1234;
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == 1000 && reply.error_number == 0);

    request.number = CORDIAL_LINUX_SYS_FSTATFS;
    request.arguments[0] = 1000;
    request.arguments[1] = 0x3000;
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == 0);

    request.number = CORDIAL_LINUX_SYS_READ;
    request.arguments[1] = 0x2000;
    request.arguments[2] = 4096;
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == 17);

    request.number = CORDIAL_LINUX_SYS_LSEEK;
    request.arguments[1] = 0;
    request.arguments[2] = 0;
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == 0);

    CordialSyscallCompatRequest foreign = request;
    foreign.process_id = 43;
    foreign.number = CORDIAL_LINUX_SYS_READ;
    int next_calls = 0;
    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &foreign, cordial_syscall_compat_translate,
               &translator, fixture_next, &next_calls, &reply) ==
           CORDIAL_SYSCALL_COMPAT_CHAINED);
    assert(reply.value == CORDIAL_LINUX_SYS_READ && next_calls == 1);

    request.number = CORDIAL_LINUX_SYS_CLOSE;
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == 0);
    assert(cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(reply.value == -EBADF);

    request.number = 999;
    assert(!cordial_syscall_compat_translate(&translator, &request, &reply));
    assert(fixture.opens == 1 && fixture.stats == 1 && fixture.reads == 1 &&
           fixture.seeks == 1 && fixture.closes == 1);

    puts("syscall compat translator: Linux result and descriptor lifecycle passed");
    return 0;
}
