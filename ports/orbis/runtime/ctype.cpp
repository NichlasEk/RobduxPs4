#include "providers.h"
#include <cstddef>
namespace {
// Bionic byte classification is ASCII and independent of the process locale.
// Keep the int argument intact: EOF and non-byte values must not wrap to ASCII.
int guest_space(int c){return c==' '||(c>=9&&c<=13);}
int guest_lower(int c){return c>='A'&&c<='Z'?c+('a'-'A'):c;}
int guest_casecmp(const char* left, const char* right) {
    for (;;) {
        const int a = guest_lower(static_cast<unsigned char>(*left++));
        const int b = guest_lower(static_cast<unsigned char>(*right++));
        if (a != b || !a) return a - b;
    }
}
int guest_ncasecmp(const char* left, const char* right, std::size_t count) {
    while (count--) {
        const int a = guest_lower(static_cast<unsigned char>(*left++));
        const int b = guest_lower(static_cast<unsigned char>(*right++));
        if (a != b || !a) return a - b;
    }
    return 0;
}
}
namespace cordial {
Symbols ctype_symbols(){return {{"isspace",reinterpret_cast<void*>(&guest_space)},
    {"tolower",reinterpret_cast<void*>(&guest_lower)},
    {"strcasecmp",reinterpret_cast<void*>(&guest_casecmp)},
    {"strncasecmp",reinterpret_cast<void*>(&guest_ncasecmp)}};}
}
