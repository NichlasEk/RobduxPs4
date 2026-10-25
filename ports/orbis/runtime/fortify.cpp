#include "fortify.h"
#include <cstdlib>
#include <cstring>

namespace {
void bounds(size_t requested, size_t available) {
    if (requested > available) std::abort();
}
}
extern "C" {
void* cordial_guest_memcpy_chk(void* to, const void* from, size_t count, size_t available) {
    bounds(count, available);
    return std::memcpy(to, from, count);
}
void* cordial_guest_memmove_chk(void* to, const void* from, size_t count, size_t available) {
    bounds(count, available);
    return std::memmove(to, from, count);
}
void* cordial_guest_memset_chk(void* to, int value, size_t count, size_t available) {
    bounds(count, available);
    return std::memset(to, value, count);
}
size_t cordial_guest_strlen_chk(const char* text, size_t available) {
    size_t count = ::strnlen(text, available);
    if (count == available) std::abort();
    return count;
}
char* cordial_guest_strchr_chk(const char* text, int value, size_t available) {
    // A match before the boundary is valid even without a subsequent NUL.
    for (size_t i = 0; i < available; ++i) {
        if (static_cast<unsigned char>(text[i]) == static_cast<unsigned char>(value))
            return const_cast<char*>(text + i);
        if (!text[i]) return nullptr;
    }
    std::abort();
}
char* cordial_guest_strcpy_chk(char* to, const char* from, size_t available) {
    size_t count = cordial_guest_strlen_chk(from, available);
    std::memcpy(to, from, count + 1);
    return to;
}
char* cordial_guest_strcat_chk(char* to, const char* from, size_t available) {
    size_t used = cordial_guest_strlen_chk(to, available);
    cordial_guest_strcpy_chk(to + used, from, available - used);
    return to;
}
char* cordial_guest_strncpy_chk(char* to, const char* from, size_t count, size_t available) {
    bounds(count, available);
    return std::strncpy(to, from, count);
}
char* cordial_guest_strncpy_chk2(char* to, const char* from, size_t count, size_t available, size_t source) {
    bounds(count, available);
    // A non-terminated source is legal if the requested prefix fits; otherwise
    // a terminator must occur before the declared source boundary.
    if (count > source && ::strnlen(from, source) == source) std::abort();
    return std::strncpy(to, from, count);
}
}
