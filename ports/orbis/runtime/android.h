#pragma once
#include "providers.h"
namespace cordial {
// Configure before guest startup using an absolute path. Keep the installed APK
// immutable. Archive ownership lasts for the process lifetime; descriptor opens
// reopen the path and verify the requested stored bytes before returning it.
bool android_open_apk(const char* path);
bool android_configure(int width_dp, int height_dp, const char* language, const char* country);
Symbols android_symbols();
Symbols looper_symbols();
}
