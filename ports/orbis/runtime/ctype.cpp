#include "providers.h"
namespace {
// Bionic byte classification is ASCII and independent of the process locale.
// Keep the int argument intact: EOF and non-byte values must not wrap to ASCII.
int guest_space(int c){return c==' '||(c>=9&&c<=13);}
int guest_lower(int c){return c>='A'&&c<='Z'?c+('a'-'A'):c;}
}
namespace cordial {
Symbols ctype_symbols(){return {{"isspace",reinterpret_cast<void*>(&guest_space)},
    {"tolower",reinterpret_cast<void*>(&guest_lower)}};}
}
