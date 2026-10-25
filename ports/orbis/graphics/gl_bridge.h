#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
int cordial_gl_start(FILE* log);
int cordial_gl_stop(void);
void* cordial_gl_proc(const char* name);
#ifdef __cplusplus
}
#endif
