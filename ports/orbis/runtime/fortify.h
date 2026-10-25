#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void* cordial_guest_memcpy_chk(void*, const void*, size_t, size_t);
void* cordial_guest_memmove_chk(void*, const void*, size_t, size_t);
void* cordial_guest_memset_chk(void*, int, size_t, size_t);
size_t cordial_guest_strlen_chk(const char*, size_t);
char* cordial_guest_strchr_chk(const char*, int, size_t);
char* cordial_guest_strcpy_chk(char*, const char*, size_t);
char* cordial_guest_strcat_chk(char*, const char*, size_t);
char* cordial_guest_strncpy_chk(char*, const char*, size_t, size_t);
char* cordial_guest_strncpy_chk2(char*, const char*, size_t, size_t, size_t);
#ifdef __cplusplus
}
#endif
