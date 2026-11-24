#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <orbis/libkernel.h>
#include <orbis/SystemService.h>

#define ROBDUX_BRIDGE_SYSCALL 263u
#define LINUX_READ_SYSCALL 0u
#define LINUX_CLOSE_SYSCALL 3u
#define LINUX_LSEEK_SYSCALL 8u
#define LINUX_FSTATFS_SYSCALL 138u
#define LINUX_OPENAT_SYSCALL 257u
#define ROBDUX_BRIDGE_REGISTER 1u
#define ROBDUX_BRIDGE_DEACTIVATE 2u
#define ROBDUX_BRIDGE_RESTORE_DATA_SLOTS 3u
#define ROBDUX_BRIDGE_FIXTURE_MODE 0x52424458u
#define ROBDUX_BRIDGE_FIXTURE_RESULT 264u
#define ROBDUX_BRIDGE_RESOURCE_MAGIC 0x52424458u

typedef struct LinuxStatfs {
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
} LinuxStatfs;

_Static_assert(sizeof(LinuxStatfs) == 120,
               "Linux x86-64 statfs layout changed");

static const unsigned char fixture_resource[] = "actual fixture bytes\n";

typedef struct RawResult {
    uint64_t rax;
    unsigned char carry;
} RawResult;

static RawResult raw_syscall(uint64_t number, uint64_t a0, uint64_t a1,
                             uint64_t a2, uint64_t a3, uint64_t a4,
                             uint64_t a5) {
    register uint64_t r10 __asm__("r10") = a3;
    register uint64_t r8 __asm__("r8") = a4;
    register uint64_t r9 __asm__("r9") = a5;
    uint64_t rax = number;
    unsigned char carry = 0;
    __asm__ volatile(
        "syscall\n\t"
        "setc %1"
        : "+a"(rax), "=qm"(carry)
        : "D"(a0), "S"(a1), "d"(a2), "r"(r10), "r"(r8), "r"(r9)
        : "rcx", "r11", "cc", "memory");
    RawResult result = {rax, carry};
    return result;
}

static RawResult bridge_control(uint64_t token, uint64_t action) {
    return raw_syscall(ROBDUX_BRIDGE_SYSCALL, token, action,
                       (uint64_t)(uintptr_t)fixture_resource,
                       sizeof(fixture_resource) - 1, 0, 0);
}

static int succeeded(RawResult result, uint64_t expected) {
    return result.carry == 0 && result.rax == expected;
}

static void report(FILE *out, const char *step, RawResult result) {
    fprintf(out, "%s carry=%u rax=%lld\n", step, (unsigned)result.carry,
            (long long)result.rax);
}

int main(void) {
    FILE *out = fopen("/data/robdux-kernel-bridge-fixture.log", "w");
    if (out == NULL) {
        return 1;
    }
    setvbuf(out, NULL, _IONBF, 0);

    const uint64_t token =
        ((uint64_t)(unsigned)getpid() << 32) ^
        (uint64_t)(uintptr_t)&raw_syscall ^ UINT64_C(0x524f424455584142);
    const char fixture_path[] = "/robdux/bridge/resource";
    unsigned char first_read[7] = {0};
    unsigned char full_read[sizeof(fixture_resource)] = {0};
    LinuxStatfs information = {0};
    int passed = token != 0;
    int registered = 0;

    fprintf(out, "BEGIN pid=%d token_nonzero=%d\n", getpid(), token != 0);
    RawResult result = bridge_control(token, ROBDUX_BRIDGE_REGISTER);
    report(out, "REGISTER", result);
    registered = succeeded(result, 0);
    passed = passed && registered;

    if (registered) {
        result = raw_syscall(
            LINUX_OPENAT_SYSCALL,
            (uint64_t)(int64_t)-100,
            (uint64_t)(uintptr_t)fixture_path,
            0,
            ROBDUX_BRIDGE_FIXTURE_MODE,
            0,
            0);
        report(out, "OWN_OPENAT", result);
        passed = passed && succeeded(result, ROBDUX_BRIDGE_FIXTURE_RESULT);

        result = raw_syscall(LINUX_FSTATFS_SYSCALL,
                             ROBDUX_BRIDGE_FIXTURE_RESULT,
                             (uint64_t)(uintptr_t)&information, 0, 0, 0, 0);
        report(out, "OWN_FSTATFS", result);
        passed = passed && succeeded(result, 0) &&
                 information.type == ROBDUX_BRIDGE_RESOURCE_MAGIC &&
                 information.blocks == sizeof(fixture_resource) - 1;

        result = raw_syscall(LINUX_READ_SYSCALL,
                             ROBDUX_BRIDGE_FIXTURE_RESULT,
                             (uint64_t)(uintptr_t)first_read, 6, 0, 0, 0);
        report(out, "OWN_READ_PREFIX", result);
        passed = passed && succeeded(result, 6) &&
                 memcmp(first_read, fixture_resource, 6) == 0;

        result = raw_syscall(LINUX_LSEEK_SYSCALL,
                             ROBDUX_BRIDGE_FIXTURE_RESULT, 0, 0, 0, 0, 0);
        report(out, "OWN_LSEEK", result);
        passed = passed && succeeded(result, 0);

        result = raw_syscall(LINUX_READ_SYSCALL,
                             ROBDUX_BRIDGE_FIXTURE_RESULT,
                             (uint64_t)(uintptr_t)full_read,
                             sizeof(full_read), 0, 0, 0);
        report(out, "OWN_READ_FULL", result);
        passed = passed &&
                 succeeded(result, sizeof(fixture_resource) - 1) &&
                 memcmp(full_read, fixture_resource,
                        sizeof(fixture_resource) - 1) == 0;

        result = raw_syscall(LINUX_CLOSE_SYSCALL,
                             ROBDUX_BRIDGE_FIXTURE_RESULT, 0, 0, 0, 0, 0);
        report(out, "OWN_CLOSE", result);
        passed = passed && succeeded(result, 0);

        fprintf(out, "FOREIGN_CHAIN_WINDOW seconds=15\n");
        sceKernelUsleep(15000000);

        result = bridge_control(token, ROBDUX_BRIDGE_DEACTIVATE);
        report(out, "DEACTIVATE", result);
        passed = passed && succeeded(result, 0);

        result = bridge_control(token, ROBDUX_BRIDGE_REGISTER);
        report(out, "REACTIVATE", result);
        passed = passed && succeeded(result, 0);

        result = bridge_control(token, ROBDUX_BRIDGE_RESTORE_DATA_SLOTS);
        report(out, "RESTORE_DATA_SLOTS", result);
        registered = 0;
        passed = passed && succeeded(result, 0);
    }

    if (registered) {
        result = bridge_control(token, ROBDUX_BRIDGE_RESTORE_DATA_SLOTS);
        report(out, "FAILSAFE_RESTORE", result);
        passed = 0;
    }

    fprintf(out, "%s full resource sequence, foreign window, data-slot restore, "
                 "slot-263 host restore pending\n",
            passed ? "PASS" : "FAIL");
    fclose(out);

    (void)sceSystemServiceLoadExec("exit", NULL);
    for (;;) {
        sceKernelUsleep(1000000);
    }
}
