#pragma once
#include <stddef.h>
/* Owned CPU graphics payloads and records; never mix with libc allocation. */
void *ps4glBufferAlloc(size_t bytes);
void *ps4glBufferAllocZero(size_t bytes);
void ps4glBufferFree(void *pointer);
size_t ps4glBufferDirectBytes(void);
