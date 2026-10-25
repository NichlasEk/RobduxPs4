#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <stdint.h>
int cordial_asset_audit(const char* name, uint64_t length, uint32_t expected_crc) {
    AAssetManager* manager = AAssetManager_fromJava(0, 0);
    AAsset* asset = AAssetManager_open(manager, name, AASSET_MODE_BUFFER);
    if (!asset) return 1;
    if ((uint64_t)AAsset_getLength(asset) != length) { AAsset_close(asset); return 2; }
    const unsigned char* bytes = AAsset_getBuffer(asset);
    if (!bytes) { AAsset_close(asset); return 3; }
    // Independent bitwise CRC, compiled with the Android headers/ABI. The
    // backend's zlib CRC alone cannot establish guest-visible readback.
    uint32_t crc = ~0u;
    for (uint64_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    AAsset_close(asset);
    return ~crc == expected_crc ? 0 : 4;
}
