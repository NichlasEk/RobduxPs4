#pragma once
#include <cstdarg>
#include <cstddef>
#include <cstdio>
namespace cordial {
int scan_vsscanf(const char*,const char*,va_list);
int scan_vfscanf(FILE*,const char*,va_list);
int format_vsnprintf(char*,size_t,const char*,va_list);
int format_vsprintf(char*,const char*,va_list);
int format_vasprintf(char**,const char*,va_list);
int format_vfprintf(FILE*,const char*,va_list);
// Correct the audited SDK's missing errno on writes to a read-only stream.
void complete_stream_error(FILE*,bool failed);
}
