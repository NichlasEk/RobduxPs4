#pragma once
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
int cordial_gl_start(FILE* log);
int cordial_gl_stop(void);
int cordial_gl_geometry(int* width,int* height);
int cordial_gl_bind(int active);
int cordial_gl_reset(void);
int cordial_gl_present(void);
int cordial_gl_read_frame(void*,size_t);
unsigned cordial_gl_present_count(void);
int cordial_gl_diagnostic(int override_version); /* Explicit standalone experiment: 0 trace, 1 GLES3, 2 integer dialect. */
void* cordial_gl_proc(const char* name);
#ifdef __cplusplus
}
#endif
