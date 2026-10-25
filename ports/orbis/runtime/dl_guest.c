#define _GNU_SOURCE
#include <dlfcn.h>
#include <link.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
_Static_assert(sizeof(Dl_info) == 32 && offsetof(Dl_info, dli_saddr) == 24, "guest Dl_info ABI");
_Static_assert(sizeof(struct dl_phdr_info) == 64 && offsetof(struct dl_phdr_info, dlpi_tls_data) == 56, "guest phdr ABI");
extern int cordial_next_anchor(void);
int cordial_collision(void) { return 101; }
struct Visit { int found, bad; void* handle; };
static int visit(struct dl_phdr_info* info, size_t size, void* data) {
    struct Visit* state = data;
    if (!info || size != sizeof(*info)) { state->bad = 1; return 0; }
    if (!info->dlpi_name || !strstr(info->dlpi_name, "libcordial_dl_guest.so")) return 0;
    ++state->found;
    if (!info->dlpi_phdr || !info->dlpi_phnum || info->dlpi_tls_modid || info->dlpi_tls_data ||
        !info->dlpi_adds || !dlsym(state->handle, "cordial_collision")) state->bad = 2;
    int covered = 0;
    uintptr_t address = (uintptr_t)&cordial_collision;
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const ElfW(Phdr)* p = &info->dlpi_phdr[i];
        if (p->p_type == PT_LOAD && address >= info->dlpi_addr + p->p_vaddr &&
            address < info->dlpi_addr + p->p_vaddr + p->p_memsz) covered = 1;
    }
    if (!covered) state->bad = 3;
    return 0;
}
static int stop(struct dl_phdr_info* info, size_t size, void* data) {
    (void)info; (void)size;
    ++*(int*)data;
    return 77;
}
int cordial_dl_test(const char* path) {
    dlerror();
    if (dlopen("/cordial-missing-library.so", RTLD_NOW)) return 1;
    if (!dlerror() || dlerror()) return 2;
    void* self = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
    if (!self || cordial_next_anchor() != 303) return 3;
    int (*own)(void) = (int(*)(void))dlsym(self, "cordial_collision");
    int (*next)(void) = (int(*)(void))dlsym(RTLD_NEXT, "cordial_collision");
    if (!own || own() != 101 || !next || next() != 202) return 4;
    if (dlsym(self, "cordial_missing_symbol") || !dlerror() || dlerror()) return 5;
    struct { uint64_t before; Dl_info info; uint64_t after; } address = {123, {0}, 456};
    if (!dladdr((void*)own, &address.info) || !address.info.dli_fname ||
        !strstr(address.info.dli_fname, "libcordial_dl_guest.so") || !address.info.dli_fbase ||
        !address.info.dli_sname || strcmp(address.info.dli_sname, "cordial_collision") ||
        address.info.dli_saddr != (void*)own || address.before != 123 || address.after != 456) return 6;
    struct Visit state = {0, 0, self};
    if (dl_iterate_phdr(visit, &state) || state.found != 1 || state.bad) return 7;
    int calls = 0;
    if (dl_iterate_phdr(stop, &calls) != 77 || calls != 1) return 8;
    if (dlclose(self)) return 9;
    return 0;
}
