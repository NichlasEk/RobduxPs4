#include "dl.h"
#include <mcpelauncher/linker.h>
#include <link.h>
#include <cstddef>

// The guest and ported loader use the Android LP64 layouts. Pin all fields
// before exposing caller buffers/callbacks across the native ABI boundary.
static_assert(sizeof(Dl_info) == 32 && offsetof(Dl_info, dli_saddr) == 24, "Android Dl_info ABI");
static_assert(sizeof(dl_phdr_info) == 64 && offsetof(dl_phdr_info, dlpi_addr) == 0 &&
    offsetof(dl_phdr_info, dlpi_name) == 8 && offsetof(dl_phdr_info, dlpi_phdr) == 16 &&
    offsetof(dl_phdr_info, dlpi_phnum) == 24 && offsetof(dl_phdr_info, dlpi_adds) == 32 &&
    offsetof(dl_phdr_info, dlpi_subs) == 40 && offsetof(dl_phdr_info, dlpi_tls_modid) == 48 &&
    offsetof(dl_phdr_info, dlpi_tls_data) == 56, "Android dl_phdr_info ABI");
namespace linker::libdl { std::unordered_map<std::string, void*> get_dl_symbols(); }
namespace cordial {
Symbols dl_symbols() {
    // init() already registers the ported Bionic libdl. Inventory the six
    // client-used, tested entries rather than registering a shadow library.
    auto registered = linker::libdl::get_dl_symbols();
    Symbols tested;
    for (const char* name : {"dlopen", "dlsym", "dlclose", "dlerror", "dladdr", "dl_iterate_phdr"})
        tested.emplace(name, registered.at(name));
    return tested;
}
}
