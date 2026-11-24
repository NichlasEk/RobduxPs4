#include "syscall_compat_policy.h"

#include <assert.h>
#include <stdio.h>

typedef struct Calls {
    int handled;
    int chained;
} Calls;

static int handle_number(void *opaque, const CordialSyscallCompatRequest *request,
                         CordialSyscallCompatReply *reply) {
    Calls *calls = opaque;
    calls->handled++;
    if (request->number != 7) {
        return 0;
    }
    reply->value = 700;
    reply->error_number = 0;
    return 1;
}

static CordialSyscallCompatReply chain_request(
    void *opaque, const CordialSyscallCompatRequest *request) {
    Calls *calls = opaque;
    CordialSyscallCompatReply reply;
    calls->chained++;
    reply.value = (int64_t)request->number;
    reply.error_number = 0;
    return reply;
}

int main(void) {
    const uint32_t firmware = 0x09600000u;
    const uintptr_t owner = (uintptr_t)0x12340000u;
    CordialSyscallCompatPolicy policy;
    CordialSyscallCompatRequest request = {42, 0x5a5a, 7, {0}};
    CordialSyscallCompatReply reply = {0, 0};
    Calls calls = {0, 0};

    cordial_syscall_compat_policy_init(&policy, firmware, owner);
    assert(!cordial_syscall_compat_policy_activate(
        &policy, 0x09500000u, owner, request.process_id, request.process_token));
    assert(!cordial_syscall_compat_policy_activate(
        &policy, firmware, owner + 1, request.process_id, request.process_token));
    assert(cordial_syscall_compat_policy_activate(
        &policy, firmware, owner, request.process_id, request.process_token));

    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &request, handle_number, &calls, chain_request, &calls,
               &reply) == CORDIAL_SYSCALL_COMPAT_HANDLED);
    assert(reply.value == 700 && calls.handled == 1 && calls.chained == 0);

    request.number = 99;
    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &request, handle_number, &calls, chain_request, &calls,
               &reply) == CORDIAL_SYSCALL_COMPAT_CHAINED);
    assert(reply.value == 99 && calls.handled == 2 && calls.chained == 1);

    request.process_id++;
    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &request, handle_number, &calls, chain_request, &calls,
               &reply) == CORDIAL_SYSCALL_COMPAT_CHAINED);
    assert(calls.handled == 2 && calls.chained == 2);

    request.process_id--;
    request.process_token++;
    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &request, handle_number, &calls, chain_request, &calls,
               &reply) == CORDIAL_SYSCALL_COMPAT_CHAINED);
    assert(calls.handled == 2 && calls.chained == 3);

    cordial_syscall_compat_policy_deactivate(&policy);
    assert(cordial_syscall_compat_policy_dispatch(
               &policy, &request, handle_number, &calls, NULL, NULL, &reply) ==
           CORDIAL_SYSCALL_COMPAT_REJECTED);
    assert(reply.value == -1 && reply.error_number == 78);

    puts("syscall compat policy: guarded handling and chaining passed");
    return 0;
}
