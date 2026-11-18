#pragma once
#include <stddef.h>
#include <stdint.h>
/* Owned CPU graphics payloads and records; never mix with libc allocation. */
enum { PS4GL_BUFFER_PAGE_BYTES=16384, PS4GL_BUFFER_HEADER_BYTES=32 };
/* Usable payload of the smallest direct mapping that fits bytes. */
static inline size_t ps4glBufferPageCapacity(size_t bytes){
    const size_t mask=PS4GL_BUFFER_PAGE_BYTES-1;
    if(bytes>SIZE_MAX-PS4GL_BUFFER_HEADER_BYTES-mask)return 0;
    return ((bytes+PS4GL_BUFFER_HEADER_BYTES+mask)&~mask)-PS4GL_BUFFER_HEADER_BYTES;
}
void *ps4glBufferAlloc(size_t bytes);
void *ps4glBufferAllocZero(size_t bytes);
void ps4glBufferFree(void *pointer);
size_t ps4glBufferDirectBytes(void);
