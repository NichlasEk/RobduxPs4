#include "vm.h"
#include <errno.h>
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#else
#include <sys/mman.h>
#endif

int32_t cordial_vm_allocate(size_t bytes, struct cordial_vm_region *region) {
    const size_t page = CORDIAL_ORBIS_PAGE_SIZE;
    if (!region || region->base || region->size || !bytes) return -EINVAL;
    if (bytes > SIZE_MAX - (page - 1)) return -EOVERFLOW;
    size_t size = (bytes + page - 1) & ~(page - 1);
    void *base = NULL;
#ifdef CORDIAL_ORBIS
    int32_t rc = sceKernelMapFlexibleMemory(&base, size,
        ORBIS_KERNEL_PROT_CPU_READ | ORBIS_KERNEL_PROT_CPU_WRITE, 0);
    if (rc) return rc;
#else
    /* Overallocate so the host control exercises the same 16 KiB boundaries.
     * The prefix/suffix are retained until successful trimming. */
    if (size > SIZE_MAX - page) return -EOVERFLOW;
    void *raw = mmap(NULL, size + page, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) return -errno;
    size_t prefix = (page - ((uintptr_t)raw & (page - 1))) & (page - 1);
    base = (char *)raw + prefix;
    if (prefix && munmap(raw, prefix)) {
        int saved = errno;
        munmap(raw, size + page);
        return -saved;
    }
    if (munmap((char *)base + size, page - prefix)) {
        int saved = errno;
        munmap(base, size + page - prefix);
        return -saved;
    }
#endif
    region->base = base;
    region->size = size;
    return 0;
}

int32_t cordial_vm_protect(const struct cordial_vm_region *region,
                          size_t offset, size_t length, unsigned protection) {
    const size_t mask = CORDIAL_ORBIS_PAGE_SIZE - 1;
    if (!region || !region->base || !length || ((uintptr_t)region->base & mask) ||
        (region->size & mask) || (offset & mask) || (length & mask) ||
        offset > region->size || length > region->size - offset ||
        (protection & ~7u)) return -EINVAL;
    /* The probe writes first, then requests RX. Refuse accidental RWX. */
    if ((protection & (CORDIAL_VM_WRITE | CORDIAL_VM_EXEC)) ==
        (CORDIAL_VM_WRITE | CORDIAL_VM_EXEC)) return -EINVAL;
    void *base = (char *)region->base + offset;
#ifdef CORDIAL_ORBIS
    return sceKernelMprotect(base, length, (int)protection);
#else
    return mprotect(base, length, (int)protection) ? -errno : 0;
#endif
}

int32_t cordial_vm_release(struct cordial_vm_region *region) {
    if (!region || !region->base || !region->size) return -EINVAL;
#ifdef CORDIAL_ORBIS
    int32_t rc = sceKernelMunmap(region->base, region->size);
#else
    int32_t rc = munmap(region->base, region->size) ? -errno : 0;
#endif
    if (!rc) {
        region->base = NULL;
        region->size = 0;
    }
    return rc;
}
