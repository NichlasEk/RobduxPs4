#ifndef CORDIAL_ORBIS_VM_H
#define CORDIAL_ORBIS_VM_H
#include <stddef.h>
#include <stdint.h>

/* Android ELF alignment and host VM granularity must not be conflated. */
#define CORDIAL_ORBIS_PAGE_SIZE ((size_t)16384)
enum cordial_vm_protection {
    CORDIAL_VM_READ = 1,
    CORDIAL_VM_WRITE = 2,
    CORDIAL_VM_EXEC = 4
};
struct cordial_vm_region {
    void *base;
    size_t size;
};

/* Zero is success; negative errno is validation/host failure. Orbis kernel
 * failures retain their original signed result for diagnostics. The caller
 * owns the region and must not copy it into another independently freed owner.
 * This is a bring-up API, not a replacement for the linker's mmap yet. */
int32_t cordial_vm_allocate(size_t bytes, struct cordial_vm_region *region);
int32_t cordial_vm_protect(const struct cordial_vm_region *region,
                          size_t offset, size_t length, unsigned protection);
int32_t cordial_vm_release(struct cordial_vm_region *region);
#endif
