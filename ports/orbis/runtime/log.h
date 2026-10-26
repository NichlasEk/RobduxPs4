#pragma once
#include "providers.h"
#include <cstdint>
namespace cordial {
// The caller retains ownership; configure before starting guest threads.
void android_log_descriptor(int fd);
Symbols log_symbols();
Symbols syslog_symbols();
void syslog_default_tag(const char*);
uint64_t syslog_dropped_messages();
}
