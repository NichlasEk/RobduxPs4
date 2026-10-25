#include <stddef.h>
#include <stdint.h>
// Alternate C identifiers keep the compiler from replacing checked imports
// with builtins. The dynamic symbols still use Android's exact ABI names.
extern void* checked_copy(void*, const void*, size_t, size_t) __asm__("__memcpy_chk");
extern void* checked_move(void*, const void*, size_t, size_t) __asm__("__memmove_chk");
extern void* checked_set(void*, int, size_t, size_t) __asm__("__memset_chk");
extern size_t checked_length(const char*, size_t) __asm__("__strlen_chk");
extern char* checked_find(const char*, int, size_t) __asm__("__strchr_chk");
extern char* checked_string(char*, const char*, size_t) __asm__("__strcpy_chk");
extern char* checked_append(char*, const char*, size_t) __asm__("__strcat_chk");
extern char* checked_prefix(char*, const char*, size_t, size_t) __asm__("__strncpy_chk");
extern char* checked_source(char*, const char*, size_t, size_t, size_t) __asm__("__strncpy_chk2");
int cordial_fortify_test(void) {
    struct { uint64_t before; char text[16]; uint64_t after; } b = {123, {0}, 456};
    if (checked_set(b.text, 'x', 16, 16) != b.text || b.text[15] != 'x') return 1;
    if (checked_copy(b.text, "abcdef", 7, 7) != b.text || checked_length(b.text, 7) != 6) return 2;
    if (checked_move(b.text + 1, b.text, 7, 7) != b.text + 1 || b.text[1] != 'a' || b.text[7]) return 3;
    if (checked_string(b.text, "ab", 3) != b.text || checked_append(b.text, "cd", 5) != b.text || b.text[4]) return 4;
    if (checked_find(b.text, 'c', 3) != b.text + 2 || checked_find(b.text, 0, 5) != b.text + 4 || checked_find(b.text, '!', 5)) return 5;
    if (checked_prefix(b.text, "abcdef", 3, 3) != b.text || b.text[2] != 'c' || b.text[3] != 'd') return 6;
    if (checked_source(b.text, "ab", 6, 6, 3) != b.text || b.text[0] != 'a' || b.text[2] || b.text[5]) return 7;
    if (checked_source(b.text, "abcdef", 3, 3, 3) != b.text || b.text[2] != 'c') return 8;
    if (checked_source(b.text, "", 0, 0, 0) != b.text || checked_copy(b.text, "", 0, 0) != b.text) return 9;
    if (checked_string(b.text, "ok", (size_t)-1) != b.text || checked_length(b.text, (size_t)-1) != 2) return 10;
    return b.before != 123 || b.after != 456 ? 11 : 0;
}
int cordial_fortify_fault(int which) {
    // Physical buffers are larger than the declared logical bounds: a missing
    // check returns normally, so only a deliberate abort can pass the control.
    char buffer[32] = "abcdef";
    switch (which) {
    case 0: checked_copy(buffer, "123456789", 9, 8); break;
    case 1: checked_move(buffer + 1, buffer, 9, 8); break;
    case 2: checked_set(buffer, 1, 9, 8); break;
    case 3: checked_length(buffer, 4); break;
    case 4: checked_find(buffer, 'f', 4); break;
    case 5: checked_string(buffer, "abcd", 4); break;
    case 6: checked_append(buffer, "x", 7); break;
    case 7: checked_prefix(buffer, "a", 9, 8); break;
    case 8: checked_source(buffer, "abcdef", 5, 8, 3); break;
    default: return 2;
    }
    return 1;
}
