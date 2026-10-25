#include "vm.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

static FILE *report;
#define CHECK(expression) do { \
    if (!(expression)) { \
        fprintf(report, "FAIL line=%d: %s\n", __LINE__, #expression); \
        goto failed; \
    } \
} while (0)

int main(void) {
    struct cordial_vm_region region = {0};
    int result = 1;
    report = stdout;
#ifdef CORDIAL_ORBIS
    report = fopen("/data/cordial-vm-probe.log", "w");
    if (!report) report = stdout;
    setvbuf(report, NULL, _IONBF, 0);
    fprintf(report, "Orbis VM probe; Roblox not loaded\n");
#else
    setvbuf(report, NULL, _IONBF, 0);
    fprintf(report, "Linux control; this is not PS4 execution\n");
#endif
    CHECK(cordial_vm_allocate(0, &region) == -EINVAL);
    CHECK(cordial_vm_allocate(SIZE_MAX, &region) == -EOVERFLOW);
    CHECK(!region.base && !region.size);
    int32_t rc = cordial_vm_allocate(CORDIAL_ORBIS_PAGE_SIZE + 1, &region);
    fprintf(report, "allocate rc=0x%08x bytes=%zu\n", (unsigned)rc, region.size);
    CHECK(rc == 0);
    CHECK(region.size == 2 * CORDIAL_ORBIS_PAGE_SIZE);
    CHECK(((uintptr_t)region.base & (CORDIAL_ORBIS_PAGE_SIZE - 1)) == 0);
    CHECK(cordial_vm_allocate(1, &region) == -EINVAL);
    CHECK(cordial_vm_protect(&region, 4096, 16384, CORDIAL_VM_READ) == -EINVAL);
    CHECK(cordial_vm_protect(&region, 0, SIZE_MAX, CORDIAL_VM_READ) == -EINVAL);
    CHECK(cordial_vm_protect(&region, region.size, 16384, CORDIAL_VM_READ) == -EINVAL);
    CHECK(cordial_vm_protect(&region, 0, region.size, 7) == -EINVAL);
    unsigned char *bytes = region.base;
    for (size_t i = 0; i < region.size; ++i) CHECK(bytes[i] == 0);
    memset(bytes, 0x5a, region.size);
    /* Own x86-64 test function: mov eax,42; ret. No client code involved. */
    const unsigned char code[] = {0xb8, 42, 0, 0, 0, 0xc3};
    memcpy(bytes, code, sizeof(code));
    rc = cordial_vm_protect(&region, 0, CORDIAL_ORBIS_PAGE_SIZE,
                           CORDIAL_VM_READ | CORDIAL_VM_EXEC);
    fprintf(report, "protect RX rc=0x%08x\n", (unsigned)rc);
    CHECK(rc == 0);
    int (*function)(void);
    _Static_assert(sizeof(function) == sizeof(region.base), "x86-64 pointer ABI");
    memcpy(&function, &region.base, sizeof(function));
    CHECK(function() == 42);
    /* A neighbouring page must remain writable. */
    bytes[CORDIAL_ORBIS_PAGE_SIZE] = 0xa5;
    CHECK(bytes[CORDIAL_ORBIS_PAGE_SIZE] == 0xa5);
    CHECK(cordial_vm_release(&region) == 0);
    CHECK(!region.base && !region.size);
    CHECK(cordial_vm_release(&region) == -EINVAL);
    fprintf(report, "PASS allocate/write/RX/execute/release and invalid ranges\n");
    result = 0;
failed:
    if (region.base) {
        rc = cordial_vm_release(&region);
        if (rc) fprintf(report, "cleanup rc=0x%08x\n", (unsigned)rc);
    }
    if (report != stdout) fclose(report);
    return result;
}
