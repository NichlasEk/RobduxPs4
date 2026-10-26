#pragma once
#ifndef CORDIAL_ORBIS
#include_next <sys/cdefs.h>
#endif
#include <stddef.h>
#include <stdint.h>
#ifndef __unused
#define __unused __attribute__((unused))
#endif
#ifndef __containerof
#define __containerof(p,t,m) ((t*)((char*)(p)-offsetof(t,m)))
#endif
typedef uintptr_t __uintptr_t;
