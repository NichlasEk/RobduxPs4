#include "syscall_compat_policy.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#include <orbis/SystemService.h>
#endif

typedef struct FixtureCalls {
    int handler;
    int next;
} FixtureCalls;

static int fixture_handler(void *opaque,
                           const CordialSyscallCompatRequest *request,
                           CordialSyscallCompatReply *reply) {
    FixtureCalls *calls = opaque;
    calls->handler++;
    if (request->number != 0x434f5244u) {
        return 0;
    }
    reply->value = (int64_t)(request->arguments[0] + request->arguments[1]);
    reply->error_number = 0;
    return 1;
}

static CordialSyscallCompatReply fixture_next(
    void *opaque, const CordialSyscallCompatRequest *request) {
    FixtureCalls *calls = opaque;
    CordialSyscallCompatReply reply;
    calls->next++;
    reply.value = (int64_t)request->number;
    reply.error_number = 0;
    return reply;
}

static uint32_t read_firmware(FILE *out) {
#ifdef CORDIAL_ORBIS
    OrbisKernelSwVersion version;
    memset(&version, 0, sizeof(version));
    version.Size = sizeof(version);
    int32_t result = sceKernelGetSystemSwVersion(&version);
    fprintf(out, "FIRMWARE rc=0x%x version=0x%08x text=%.*s\n",
            (unsigned)result, version.Version,
            (int)sizeof(version.VersionString), version.VersionString);
    return result == 0 ? version.Version : 0;
#else
    const uint32_t version = 0x09600000u;
    fprintf(out, "FIRMWARE host-fixture version=0x%08x\n", version);
    return version;
#endif
}

int main(void) {
#ifdef CORDIAL_ORBIS
    FILE *out = fopen("/data/cordial-syscall-compat-fixture.log", "w");
    if (out == NULL) {
        return 1;
    }
    setvbuf(out, NULL, _IONBF, 0);
#else
    FILE *out = stdout;
#endif
    const int process_id = getpid();
    const uintptr_t owner = (uintptr_t)&fixture_next;
    const uint32_t firmware = read_firmware(out);
    const uint64_t token = ((uint64_t)(unsigned)process_id << 32) ^
                           (uint64_t)owner ^ UINT64_C(0x434f524449414c);
    CordialSyscallCompatPolicy policy;
    CordialSyscallCompatRequest request = {
        process_id, token, 0x434f5244u, {20, 22, 0, 0, 0, 0}};
    CordialSyscallCompatReply reply = {0, 0};
    FixtureCalls calls = {0, 0};
    int passed = firmware != 0 && process_id > 0 && token != 0;

    fprintf(out, "BEGIN pid=%d token_nonzero=%d owner_nonzero=%d\n",
            process_id, token != 0, owner != 0);
    cordial_syscall_compat_policy_init(&policy, firmware, owner);
    passed = passed && cordial_syscall_compat_policy_activate(
                           &policy, firmware, owner, process_id, token);
    passed = passed && cordial_syscall_compat_policy_dispatch(
                           &policy, &request, fixture_handler, &calls,
                           fixture_next, &calls, &reply) ==
                           CORDIAL_SYSCALL_COMPAT_HANDLED;
    passed = passed && reply.value == 42 && calls.handler == 1 && calls.next == 0;
    fprintf(out, "OWN handled=%d next=%d value=%lld\n", calls.handler,
            calls.next, (long long)reply.value);

    request.number = 0x554e4b4eu;
    passed = passed && cordial_syscall_compat_policy_dispatch(
                           &policy, &request, fixture_handler, &calls,
                           fixture_next, &calls, &reply) ==
                           CORDIAL_SYSCALL_COMPAT_CHAINED;
    passed = passed && reply.value == (int64_t)request.number &&
             calls.handler == 2 && calls.next == 1;
    fprintf(out, "UNKNOWN handled=%d next=%d value=%lld\n", calls.handler,
            calls.next, (long long)reply.value);

    request.process_id++;
    passed = passed && cordial_syscall_compat_policy_dispatch(
                           &policy, &request, fixture_handler, &calls,
                           fixture_next, &calls, &reply) ==
                           CORDIAL_SYSCALL_COMPAT_CHAINED;
    passed = passed && calls.handler == 2 && calls.next == 2;
    fprintf(out, "FOREIGN handled=%d next=%d\n", calls.handler, calls.next);

    cordial_syscall_compat_policy_deactivate(&policy);
    fprintf(out, "%s synthetic process isolation and owner chaining\n",
            passed ? "PASS" : "FAIL");
#ifdef CORDIAL_ORBIS
    fclose(out);
    int32_t exit_result = sceSystemServiceLoadExec("exit", NULL);
    out = fopen("/data/cordial-syscall-compat-fixture.log", "a");
    if (out != NULL) {
        fprintf(out, "FAIL system exit unexpectedly returned rc=0x%x\n",
                (unsigned)exit_result);
        fclose(out);
    }
    for (;;) {
        sceKernelUsleep(1000000);
    }
#endif
    return passed ? 0 : 1;
}
