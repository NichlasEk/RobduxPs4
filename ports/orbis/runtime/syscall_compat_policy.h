#ifndef CORDIAL_ORBIS_SYSCALL_COMPAT_POLICY_H
#define CORDIAL_ORBIS_SYSCALL_COMPAT_POLICY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CordialSyscallCompatResult {
    CORDIAL_SYSCALL_COMPAT_CHAINED = 0,
    CORDIAL_SYSCALL_COMPAT_HANDLED = 1,
    CORDIAL_SYSCALL_COMPAT_REJECTED = 2,
} CordialSyscallCompatResult;

typedef struct CordialSyscallCompatRequest {
    int process_id;
    uint64_t process_token;
    uint64_t number;
    uint64_t arguments[6];
} CordialSyscallCompatRequest;

typedef struct CordialSyscallCompatReply {
    int64_t value;
    int error_number;
} CordialSyscallCompatReply;

typedef int (*CordialSyscallCompatHandler)(
    void *context,
    const CordialSyscallCompatRequest *request,
    CordialSyscallCompatReply *reply);

typedef CordialSyscallCompatReply (*CordialSyscallCompatNext)(
    void *context,
    const CordialSyscallCompatRequest *request);

typedef struct CordialSyscallCompatPolicy {
    uint32_t expected_firmware;
    uintptr_t expected_owner;
    int process_id;
    uint64_t process_token;
    int active;
} CordialSyscallCompatPolicy;

void cordial_syscall_compat_policy_init(
    CordialSyscallCompatPolicy *policy,
    uint32_t expected_firmware,
    uintptr_t expected_owner);

int cordial_syscall_compat_policy_activate(
    CordialSyscallCompatPolicy *policy,
    uint32_t observed_firmware,
    uintptr_t observed_owner,
    int process_id,
    uint64_t process_token);

void cordial_syscall_compat_policy_deactivate(CordialSyscallCompatPolicy *policy);

CordialSyscallCompatResult cordial_syscall_compat_policy_dispatch(
    const CordialSyscallCompatPolicy *policy,
    const CordialSyscallCompatRequest *request,
    CordialSyscallCompatHandler handler,
    void *handler_context,
    CordialSyscallCompatNext next,
    void *next_context,
    CordialSyscallCompatReply *reply);

#ifdef __cplusplus
}
#endif

#endif
