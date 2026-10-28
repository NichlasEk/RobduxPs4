#pragma once
#include "providers.h"
#include <cstdint>
#include <vector>
namespace cordial {
// Configure before guest startup using an absolute path. Keep the installed APK
// immutable. Archive ownership lasts for the process lifetime; descriptor opens
// reopen the path and verify the requested stored bytes before returning it.
bool android_open_apk(const char* path);
bool android_configure(int width_dp, int height_dp, const char* language, const char* country);
Symbols android_symbols();
Symbols looper_symbols();
// Metadata only: no descriptors, callback addresses, or application payloads.
struct LooperSnapshot {
    uint64_t id, polls, callbacks, timeouts, errors, wakes;
    unsigned registrations, pending;
    int last_timeout;
};
std::vector<LooperSnapshot> looper_snapshots();
}
