#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/configuration.h>
#include <stdint.h>
#include <string.h>
extern int cordial_probe_configuration(void);
extern int cordial_probe_asset_descriptor(int, int64_t, int64_t);
_Static_assert(sizeof(off_t) == 8, "Android LP64 asset offsets");

int cordial_android_test(void) {
    AAssetManager* manager = AAssetManager_fromJava(0, 0);
    if (!manager) return 1;
    if (AAssetManager_open(manager, "missing", AASSET_MODE_BUFFER) ||
        AAssetManager_open(manager, "../escape", AASSET_MODE_BUFFER) ||
        AAssetManager_open(manager, "/stored.bin", AASSET_MODE_BUFFER) ||
        AAssetManager_open(manager, "bad.bin", AASSET_MODE_BUFFER)) return 2;
    AAsset* stored = AAssetManager_open(manager, "stored.bin", AASSET_MODE_BUFFER);
    AAsset* zipped = AAssetManager_open(manager, "deflated.bin", AASSET_MODE_BUFFER);
    AAsset* empty = AAssetManager_open(manager, "empty.bin", AASSET_MODE_BUFFER);
    if (!stored || !zipped || !empty || stored == zipped) return 3;
    if (AAsset_getLength(stored) != 8 || memcmp(AAsset_getBuffer(stored), "stored!", 8) ||
        AAsset_getLength(zipped) != 1024 || AAsset_getLength(empty) != 0 || !AAsset_getBuffer(empty)) return 4;
    const unsigned char* bytes = AAsset_getBuffer(zipped);
    for (int i = 0; i < 1024; ++i) if (bytes[i] != (unsigned char)i) return 5;
    struct { uint64_t before; off_t offset, length; uint64_t after; } fd = {123, -77, -88, 456};
    if (AAsset_openFileDescriptor(zipped, &fd.offset, &fd.length) >= 0 || fd.offset != -77 || fd.length != -88) return 6;
    int descriptor = AAsset_openFileDescriptor(stored, &fd.offset, &fd.length);
    if (descriptor < 0 || fd.offset < 0 || fd.length != 8 || fd.before != 123 || fd.after != 456) return 7;
    AAsset_close(stored);
    if (cordial_probe_asset_descriptor(descriptor, fd.offset, fd.length)) return 8;
    if (bytes[511] != 255) return 9;
    AAsset_close(zipped);
    AAsset_close(empty);

    AConfiguration* first = AConfiguration_new();
    AConfiguration* second = AConfiguration_new();
    if (!first || !second || AConfiguration_getScreenWidthDp(first) != 0) return 10;
    AConfiguration_fromAssetManager(first, manager);
    if (AConfiguration_getScreenWidthDp(first) != 1280 || AConfiguration_getScreenHeightDp(first) != 720 ||
        AConfiguration_getScreenSize(first) != ACONFIGURATION_SCREENSIZE_XLARGE ||
        AConfiguration_getNavHidden(first) != ACONFIGURATION_NAVHIDDEN_NO) return 11;
    struct { unsigned char before; char language[2], country[2]; unsigned char after; } locale = {123, {0}, {0}, 231};
    AConfiguration_getLanguage(first, locale.language);
    AConfiguration_getCountry(first, locale.country);
    if (memcmp(locale.language, "en", 2) || memcmp(locale.country, "US", 2) || locale.before != 123 || locale.after != 231) return 12;
    if (cordial_probe_configuration()) return 13;
    AConfiguration_fromAssetManager(second, manager);
    if (AConfiguration_getScreenWidthDp(first) != 1280 || AConfiguration_getScreenWidthDp(second) != 1920) return 14;
    AConfiguration_fromAssetManager(first, manager);
    AConfiguration_getLanguage(first, locale.language);
    AConfiguration_getCountry(first, locale.country);
    if (AConfiguration_getScreenHeightDp(first) != 1080 || memcmp(locale.language, "sv", 2) ||
        memcmp(locale.country, "SE", 2) || locale.after != 231) return 15;
    AConfiguration_delete(first);
    AConfiguration_delete(second);
    return 0;
}
int cordial_asset_worker(void) {
    AAssetManager* manager = AAssetManager_fromJava(0, 0);
    for (int round = 0; round < 32; ++round) {
        AAsset* asset = AAssetManager_open(manager, "deflated.bin", AASSET_MODE_BUFFER);
        if (!asset || AAsset_getLength(asset) != 1024) return 1;
        const unsigned char* bytes = AAsset_getBuffer(asset);
        int failed = 0;
        for (int i = 0; i < 1024; ++i) if (bytes[i] != (unsigned char)i) failed = 2;
        AAsset_close(asset);
        if (failed) return failed;
    }
    return 0;
}
