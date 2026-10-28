#pragma once
#include <stddef.h>
/* CPU buffer stores, map and draw staging only; never mix with libc allocation. */
void *ps4glBufferAlloc(size_t bytes);
void ps4glBufferFree(void *pointer);
size_t ps4glBufferDirectBytes(void);
