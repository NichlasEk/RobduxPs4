#pragma once
#include "providers.h"
namespace cordial { Symbols media_format_symbols(); }

#include <cstddef>
#include <cstdint>
namespace cordial {
const char* media_string(void* format, const char* key);
bool media_integer(void* format, const char* key, int32_t* value);
bool media_buffer(void* format, const char* key, const uint8_t** data, size_t* size);
void* media_video_format(int width, int height);
Symbols codec_symbols();
}
