#pragma once
#include "providers.h"
#include <cstdint>
namespace cordial {
Symbols signal_symbols();
void set_crash_log_module(uintptr_t base);
void install_crash_logger(const char* path);
}
