#include "app_start_trace.h"
#include "android.h"
#include "menu_profile.h"
#include "surface.h"
#include <ziparchive/zip_archive.h>
#include <zlib.h>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <unistd.h>
#include <fcntl.h>
#include "resource_event.h"
#include <cerrno>

namespace {
struct Configuration { int width, height, size, nav; char language[2], country[2]; };
struct Manager { ZipArchiveHandle archive; char* path; } manager{};
struct Asset { unsigned char* bytes; ZipEntry entry; uint64_t profile_key; };
struct AssetTiming {
    unsigned slot,status=1;
    AssetTiming(uint64_t key,unsigned kind):slot(cordial_menu_profile_asset_begin(key,kind)){}
    ~AssetTiming(){cordial_menu_profile_asset_end(slot,status);}
    void phase(unsigned p){cordial_menu_profile_asset_phase(slot,p);}
    void size(const ZipEntry& e){cordial_menu_profile_asset_size(slot,e.uncompressed_length,e.compressed_length);}
};
Configuration current{};
std::atomic_flag state_lock = ATOMIC_FLAG_INIT;
struct Guard {
    Guard() { while (state_lock.test_and_set(std::memory_order_acquire)) {} }
    ~Guard() { state_lock.clear(std::memory_order_release); }
};
bool asset_name(const char* name) {
    if (!name || !*name || *name == '/' || ::strnlen(name, 4001) > 4000) return false;
    const char* component = name;
    for (const char* p = name;; ++p) {
        if (*p == '\\') return false;
        if (!*p || *p == '/') {
            size_t n = p - component;
            if (!n || (n == 1 && *component == '.') ||
                (n == 2 && component[0] == '.' && component[1] == '.')) return false;
            if (!*p) return true;
            component = p + 1;
        }
    }
}
void hardware_buffer_ref(void*) {} // No guest hardware buffer is produced by the image reader.
void* manager_from_java(void*, void*) {
    // Matches Cordial's owned Java AssetManager boundary: one installed manager.
    // Java class/lifecycle validation is a separate JNI integration gate.
    Guard guard;
    return manager.archive ? &manager : nullptr;
}
static void* open_asset(void* handle, const char* name, int mode) {
    if (handle != &manager || mode < 0 || mode > 3 || !asset_name(name)) return nullptr;
    uint64_t profile_key=cordial_menu_profile_asset_id(name);
    if(cordial_resource_event)cordial_resource_event(APK_REQUEST,profile_key,0,0,nullptr,0);
    AssetTiming timing(profile_key,0);
    Guard guard;
    timing.phase(2);
    if (!manager.archive) return nullptr;
    char path[4096];
    std::snprintf(path, sizeof(path), "assets/%s", name);
    ZipEntry entry{};
    if (FindEntry(manager.archive, path, &entry) != 0){
        if(cordial_resource_event)cordial_resource_event(APK_READY,profile_key,0,1,nullptr,0);
        return nullptr;
    }
    timing.size(entry);timing.phase(3);timing.status=2;
    auto* asset = static_cast<Asset*>(std::calloc(1, sizeof(Asset)));
    if (!asset) return nullptr;
    asset->bytes = static_cast<unsigned char*>(std::malloc(entry.uncompressed_length ? entry.uncompressed_length : 1));
    bool valid=asset->bytes!=nullptr;
    if(valid){timing.phase(4);timing.status=3;valid=ExtractToMemory(manager.archive,&entry,asset->bytes,entry.uncompressed_length)==0;}
    if(valid){timing.phase(5);timing.status=4;valid=crc32(0,asset->bytes,entry.uncompressed_length)==entry.crc32;}
    timing.phase(0);
    if(cordial_resource_event)cordial_resource_event(APK_READY,profile_key,0,valid?0:timing.status,valid?asset->bytes:nullptr,entry.uncompressed_length);
    if (!valid) {
        std::free(asset->bytes);
        std::free(asset);
        return nullptr;
    }
    // Upstream ziparchive disables CRC validation. Verify it at this boundary
    // so a corrupt asset is never presented as successfully decompressed data.
    asset->entry = entry;asset->profile_key=profile_key;timing.status=0;
    return asset;
}
void* asset_open(void* handle,const char* name,int mode){
    void* asset=open_asset(handle,name,mode);
    cordial::app_start_result("asset-open",mode,asset!=nullptr,__builtin_return_address(0));
    return asset;
}
const void* asset_buffer(Asset* asset) { return asset ? asset->bytes : nullptr; }
int64_t asset_length(Asset* asset) { return asset ? asset->entry.uncompressed_length : 0; }
void asset_close(Asset* asset) {
    if (!asset) return;
    std::free(asset->bytes);
    std::free(asset);
}
int asset_descriptor(Asset* asset, int64_t* offset, int64_t* length) {
    if (!asset || asset->entry.method != kCompressStored) return -1;
    AssetTiming timing(asset->profile_key,1);timing.size(asset->entry);timing.status=5;
    Guard guard;
    timing.phase(6);
    // Reopen the installed, immutable APK: Orbis/shadPS4 does not provide a
    // usable dup on every target. Verify the exact stored range before handing
    // ownership to the guest, so replacing the path cannot silently substitute
    // different asset bytes. An independent file position is intentional.
    int fd = open(manager.path, O_RDONLY);
    if (fd < 0) return -1;
    unsigned char buffer[4096];
    size_t done = 0;
    while (done < asset->entry.uncompressed_length) {
        size_t count = asset->entry.uncompressed_length - done;
        if (count > sizeof(buffer)) count = sizeof(buffer);
        ssize_t got = pread(fd, buffer, count, asset->entry.offset + done);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0 || std::memcmp(buffer, asset->bytes + done, got)) {
            close(fd);
            return -1;
        }
        done += got;
    }
    if (offset) *offset = asset->entry.offset;
    if (length) *length = asset->entry.uncompressed_length;
    timing.status=0;return fd;
}
void* config_new() { return std::calloc(1, sizeof(Configuration)); }
void config_delete(void* config) { std::free(config); }
void config_refresh(Configuration* config, void* handle) {
    if (!config || handle != &manager) return;
    Guard guard;
    if (manager.archive) *config = current;
}
void config_language(Configuration* config, char* out) {
    if (config && out) std::memcpy(out, config->language, 2);
}
void config_country(Configuration* config, char* out) {
    if (config && out) std::memcpy(out, config->country, 2);
}
int config_width(Configuration* config) { return config ? config->width : 0; }
int config_height(Configuration* config) { return config ? config->height : 0; }
int config_size(Configuration* config) { return config ? config->size : 0; }
int config_nav(Configuration* config) { return config ? config->nav : 0; }
}
namespace cordial {
bool android_open_apk(const char* path) {
    if (!path || path[0] != '/') return false;
    Guard guard;
    if (manager.archive) return false;
    char* owned_path = ::strdup(path);
    if (!owned_path) return false;
    ZipArchiveHandle archive{};
    if (OpenArchive(path, &archive) != 0) {
        if (archive) CloseArchive(archive);
        std::free(owned_path);
        return false;
    }
    manager.archive = archive;
    manager.path = owned_path;
    return true;
}
bool android_configure(int width, int height, const char* language, const char* country) {
    if (width <= 0 || height <= 0 || !language || !country ||
        ::strnlen(language, 3) != 2 || ::strnlen(country, 3) != 2) return false;
    int smallest = width < height ? width : height;
    Guard guard;
    current.width = width;
    current.height = height;
    current.size = smallest >= 720 ? 4 : smallest >= 480 ? 3 : smallest >= 320 ? 2 : 1;
    current.nav = 1;
    std::memcpy(current.language, language, 2);
    std::memcpy(current.country, country, 2);
    return true;
}
Symbols android_symbols() {
    Symbols symbols = {
        {"AHardwareBuffer_acquire", reinterpret_cast<void*>(&hardware_buffer_ref)},
        {"AHardwareBuffer_release", reinterpret_cast<void*>(&hardware_buffer_ref)},
#define ANDROID_SYMBOL(name, function) {#name, reinterpret_cast<void*>(&function)},
#include "android_symbols.inc"
#undef ANDROID_SYMBOL
    };
    auto loopers=looper_symbols();symbols.insert(loopers.begin(),loopers.end());
    auto windows=window_symbols();symbols.insert(windows.begin(),windows.end());
    return symbols;
}
}
