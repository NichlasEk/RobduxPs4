#pragma once
#include "providers.h"
namespace cordial {
// The caller retains ownership; configure before starting guest threads.
void android_log_descriptor(int fd);
Symbols log_symbols();
}
