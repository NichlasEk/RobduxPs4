#ifndef PS4GL_GLSL_H
#define PS4GL_GLSL_H
#include <stddef.h>
#include <stdint.h>
#include "ps4gl-bindings.h"
/* Single-threaded compiler owner. Explicit Vulkan GLSL or bounded legacy GLSL.
 * Output is caller-owned malloc storage; failure returns NULL and zero bytes. */
typedef struct PS4GLCompilerStats {
 uint64_t hits,misses,writes,write_errors,preprocesses,compiles,links;
} PS4GLCompilerStats;
void ps4glGLSLGetStats(PS4GLCompilerStats*);
/* Configure while the owner is idle. Zero also clears the session cache. */
void ps4glGLSLSetSessionCache(int enabled);
int ps4glGLSLSetDiskCache(int enabled);
int ps4glGLSLInitialize(void);
void ps4glGLSLFinalize(void);
/* Opt-in worker. Call only from the compiler owner after Initialize. Progress
 * runs on that owner while waiting; it must not reenter any compiler API.
 * Compile retains synchronous result semantics. Finalize joins the worker. */
int ps4glGLSLStartWorker(void (*progress)(void));
/* Explicit experiment: ES300 sources use ES310 implicit integer conversions. */
void ps4glLegacyIntegerCompatibility(int enabled);
int ps4glCompileVulkanGLSL(int fragment, const char *source, uint32_t **words,
                          size_t *bytes, char *log, size_t log_capacity);
int ps4glLinkVulkanGLSL(const char *, const char *, uint32_t **, size_t *, uint32_t **, size_t *, char *, size_t);
int ps4glCompileLegacyGLSL(int, const char *, uint32_t **, size_t *, char *, size_t);
int ps4glLinkLegacyGLSL(const char *, const char *, const PS4GLAttributeBinding *, size_t, uint32_t **, size_t *, uint32_t **, size_t *, char *, size_t);
int ps4glLinkBoundVulkanGLSL(const char *, const char *, const PS4GLAttributeBinding *, size_t, uint32_t **, size_t *, uint32_t **, size_t *, char *, size_t);
#endif
