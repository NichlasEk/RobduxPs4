#include "syscall_compat_policy.h"

#include <stddef.h>

static CordialSyscallCompatReply rejected_reply(void) {
    CordialSyscallCompatReply reply;
    reply.value = -1;
    reply.error_number = 78;
    return reply;
}

void cordial_syscall_compat_policy_init(
    CordialSyscallCompatPolicy *policy,
    uint32_t expected_firmware,
    uintptr_t expected_owner) {
    if (policy == NULL) {
        return;
    }
    policy->expected_firmware = expected_firmware;
    policy->expected_owner = expected_owner;
    policy->process_id = -1;
    policy->process_token = 0;
    policy->active = 0;
}

int cordial_syscall_compat_policy_activate(
    CordialSyscallCompatPolicy *policy,
    uint32_t observed_firmware,
    uintptr_t observed_owner,
    int process_id,
    uint64_t process_token) {
    if (policy == NULL || policy->expected_firmware == 0 ||
        observed_firmware != policy->expected_firmware ||
        policy->expected_owner == 0 || observed_owner != policy->expected_owner ||
        process_id <= 0 || process_token == 0) {
        return 0;
    }
    policy->process_id = process_id;
    policy->process_token = process_token;
    policy->active = 1;
    return 1;
}

void cordial_syscall_compat_policy_deactivate(CordialSyscallCompatPolicy *policy) {
    if (policy == NULL) {
        return;
    }
    policy->process_id = -1;
    policy->process_token = 0;
    policy->active = 0;
}

CordialSyscallCompatResult cordial_syscall_compat_policy_dispatch(
    const CordialSyscallCompatPolicy *policy,
    const CordialSyscallCompatRequest *request,
    CordialSyscallCompatHandler handler,
    void *handler_context,
    CordialSyscallCompatNext next,
    void *next_context,
    CordialSyscallCompatReply *reply) {
    if (request == NULL || reply == NULL) {
        return CORDIAL_SYSCALL_COMPAT_REJECTED;
    }

    if (policy != NULL && policy->active && handler != NULL &&
        request->process_id == policy->process_id &&
        request->process_token == policy->process_token &&
        handler(handler_context, request, reply)) {
        return CORDIAL_SYSCALL_COMPAT_HANDLED;
    }

    if (next == NULL) {
        *reply = rejected_reply();
        return CORDIAL_SYSCALL_COMPAT_REJECTED;
    }
    *reply = next(next_context, request);
    return CORDIAL_SYSCALL_COMPAT_CHAINED;
}
