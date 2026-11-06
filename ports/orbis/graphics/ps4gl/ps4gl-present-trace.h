#ifndef PS4GL_PRESENT_TRACE_H
#define PS4GL_PRESENT_TRACE_H
#include "ps4gl.h"
typedef struct {
  PS4GLContext *context;
  int handle,index,submitted;
  int64_t argument;
  uint64_t start;
} PS4GLPresentTrace;
void ps4glPresentTraceBegin(PS4GLPresentTrace *,PS4GLContext *);
void ps4glPresentTraceEnd(void);
#endif
