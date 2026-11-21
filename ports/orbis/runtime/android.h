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
#ifdef CORDIAL_ORBIS
void enable_looper_event_wakeup();
#endif
// Metadata only: no descriptors, callback addresses, or application payloads.
struct LooperSnapshot {
    uint64_t id, polls, callbacks, timeouts, errors, wakes, idle_sleeps;
    unsigned registrations, pending;
    int last_timeout;
};
std::vector<LooperSnapshot> looper_snapshots();
// Startup gate belongs to the client; disabled until it has presented 120 frames.
void set_looper_idle_backoff(bool enabled);
}
