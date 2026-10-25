#include "media.h"
#include <map>
#include <string>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <utility>
namespace {
#define MEDIA_KEY(name, value) const char* key_##name = value;
#include "media_keys.inc"
#undef MEDIA_KEY

enum class Type { Integer, Float, String, Buffer };
struct Value {
    Type type;
    int32_t integer{};
    float number{};
    std::string string;
    std::vector<unsigned char> buffer;
};
struct Format { std::map<std::string, Value> values; std::string description; };
Format* create() { return new Format; }
int32_t destroy(Format* format) { delete format; return 0; }
void put(Format* format, const char* key, Value value) {
    if (!format || !key) return;
    format->values.insert_or_assign(key, std::move(value));
    format->description.clear();
}
void set_integer(Format* format, const char* key, int32_t number) {
    Value value{Type::Integer}; value.integer = number; put(format, key, std::move(value));
}
void set_float(Format* format, const char* key, float number) {
    Value value{Type::Float}; value.number = number; put(format, key, std::move(value));
}
void set_string(Format* format, const char* key, const char* text) {
    if (!text) return;
    Value value{Type::String}; value.string = text; put(format, key, std::move(value));
}
void set_buffer(Format* format, const char* key, const void* data, size_t size) {
    if (!data && size) return;
    Value value{Type::Buffer};
    if (size) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        value.buffer.assign(bytes, bytes + size);
    }
    put(format, key, std::move(value));
}
bool get_integer(Format* format, const char* key, int32_t* out) {
    if (!format || !key || !out) return false;
    auto it = format->values.find(key);
    if (it == format->values.end() || it->second.type != Type::Integer) return false;
    *out = it->second.integer; return true;
}
bool get_buffer(Format* format, const char* key, void** data, size_t* size) {
    if (!format || !key || !data || !size) return false;
    auto it = format->values.find(key);
    if (it == format->values.end() || it->second.type != Type::Buffer) return false;
    *data = it->second.buffer.data(); *size = it->second.buffer.size(); return true;
}
const char* describe(Format* format) {
    if (!format) return nullptr;
    std::string text = "{";
    for (const auto& pair : format->values) {
        if (text.size() > 1) text += ", ";
        text += pair.first; text += ": ";
        const auto& value = pair.second;
        char number[96];
        switch (value.type) {
        case Type::Integer:
            std::snprintf(number, sizeof(number), "int32(%d)", value.integer); text += number; break;
        case Type::Float:
            std::snprintf(number, sizeof(number), "float(%.9g)", static_cast<double>(value.number)); text += number; break;
        case Type::String: text += "string(\"" + value.string + "\")"; break;
        case Type::Buffer:
            std::snprintf(number, sizeof(number), "buffer(%zu bytes)", value.buffer.size()); text += number; break;
        }
    }
    text += "}"; format->description = std::move(text);
    return format->description.c_str();
}
}
namespace cordial {
Symbols media_format_symbols() {
    return {
#define MEDIA_KEY(name, value) {"AMEDIAFORMAT_KEY_" #name, &key_##name},
#include "media_keys.inc"
#undef MEDIA_KEY
        {"AMediaFormat_new", reinterpret_cast<void*>(&create)},
        {"AMediaFormat_delete", reinterpret_cast<void*>(&destroy)},
        {"AMediaFormat_toString", reinterpret_cast<void*>(&describe)},
        {"AMediaFormat_getInt32", reinterpret_cast<void*>(&get_integer)},
        {"AMediaFormat_getBuffer", reinterpret_cast<void*>(&get_buffer)},
        {"AMediaFormat_setInt32", reinterpret_cast<void*>(&set_integer)},
        {"AMediaFormat_setFloat", reinterpret_cast<void*>(&set_float)},
        {"AMediaFormat_setString", reinterpret_cast<void*>(&set_string)},
        {"AMediaFormat_setBuffer", reinterpret_cast<void*>(&set_buffer)},
    };
}
}
