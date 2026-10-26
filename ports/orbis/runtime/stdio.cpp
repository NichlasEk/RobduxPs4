#include "epoll_ownership.h"
#include "providers.h"
#include "event_counter.h"
#include "message_errors.h"
#include "error.h"
#include "paths.h"
#include "format.h"
#include <cstdarg>
#include <cstdlib>
#include <climits>
#include <cstdio>
#include <sys/types.h>
#include <cerrno>
#include <cstring>
#include <stdint.h>
#ifdef CORDIAL_ORBIS
#include <stdio_ext.h>
#endif
extern "C" int* cordial_guest_errno();
// Overridden by the epoll bridge when linked; receives a native stream.
extern "C" __attribute__((weak)) int cordial_native_fclose(FILE* f){return ::fclose(f);}
namespace {
// Old Android headers compute &__sF[index] with a 152-byte x86-64 stride.
// These opaque identities are translated at every public FILE-taking boundary;
// their storage is never interpreted as a native SDK FILE.
struct alignas(8) LegacyFile { unsigned char opaque[152]; };
static LegacyFile standard_streams[3]{};
static FILE* guest_input=reinterpret_cast<FILE*>(&standard_streams[0]);
static FILE* guest_output=reinterpret_cast<FILE*>(&standard_streams[1]);
static FILE* guest_errors=reinterpret_cast<FILE*>(&standard_streams[2]);
static_assert(sizeof(LegacyFile)==152 && alignof(LegacyFile)==8,"Bionic legacy stream identity ABI");
FILE* native_stream(FILE* file) {
    if(file==reinterpret_cast<FILE*>(&standard_streams[0]))return stdin;
    if(file==reinterpret_cast<FILE*>(&standard_streams[1]))return stdout;
    if(file==reinterpret_cast<FILE*>(&standard_streams[2]))return stderr;
    return file; // fopen/fdopen still return opaque native handles; NULL stays NULL.
}
static_assert(sizeof(long)==8 && sizeof(off_t)==8 && sizeof(size_t)==8, "Android x86-64 stdio ABI");
struct ErrnoScope {
    int saved=errno;
    ErrnoScope() { errno=0; }
    ~ErrnoScope() {
        if(errno) *cordial_guest_errno()=cordial::guest_error(errno,false);
        errno=saved;
    }
};
#define STDIO(ret, name, args, call) ret bridge_##name args { ErrnoScope error; return ::name call; }
FILE* bridge_fopen(const char* path,const char* mode) {
    ErrnoScope error;std::string absolute;
    if(!cordial::guest_path(path,absolute))return nullptr;
    return ::fopen(absolute.c_str(),mode);
}
FILE* bridge_fdopen(int fd,const char* mode) {
    ErrnoScope error;
    // Native stdio bypasses the managed I/O providers. Refuse until its
    // buffering/ownership contract is implemented for counter/epoll descriptors.
    if(cordial::events::owns(fd)||cordial_epoll_owned(fd)||cordial_timer_owned(fd)){errno=ENOTSUP;return nullptr;}
    return ::fdopen(fd,mode);
}
int bridge_fclose(FILE* f){ErrnoScope error;FILE* native=native_stream(f);cordial::net::forget_message_error(::fileno(native));return cordial_native_fclose(native);}
STDIO(int, fflush, (FILE* f), (native_stream(f)))
bool block_overflow(size_t size,size_t count,FILE* stream) {
    if(!size||count<=SIZE_MAX/size)return false;
    ::flockfile(stream);
#ifdef CORDIAL_ORBIS
    // Audited hash-pinned SDK __fseterr sets F_ERR without moving the stream.
    ::__fseterr(stream);
#elif defined(__GLIBC__)
    stream->_flags|=_IO_ERR_SEEN;
#else
#error Native stdio error-flag adapter required
#endif
    ::funlockfile(stream);errno=EOVERFLOW;return true;
}
size_t bridge_fread(void* p,size_t s,size_t n,FILE* f) {
    ErrnoScope error;f=native_stream(f);
    if(block_overflow(s,n,f))return 0;
    return ::fread(p,s,n,f);
}
size_t bridge_fwrite(const void* p,size_t s,size_t n,FILE* f) {
    ErrnoScope error;
    f=native_stream(f);
    if(block_overflow(s,n,f))return 0;
    size_t result=::fwrite(p,s,n,f);
    cordial::complete_stream_error(f,s && result<n);
    return result;
}
size_t bridge___fread_chk(void* p,size_t s,size_t n,FILE* f,size_t available) {
    // Multiplication overflow belongs to the ordinary stream error path.
    if((!s||n<=SIZE_MAX/s)&&s*n>available)std::abort();
    return bridge_fread(p,s,n,f);
}
size_t bridge___fwrite_chk(const void* p,size_t s,size_t n,FILE* f,size_t available) {
    if((!s||n<=SIZE_MAX/s)&&s*n>available)std::abort();
    return bridge_fwrite(p,s,n,f);
}
STDIO(char*, fgets, (char* p,int n,FILE* f), (p,n,native_stream(f)))
STDIO(int, fgetc, (FILE* f), (native_stream(f)))
STDIO(int, getc, (FILE* f), (native_stream(f)))
STDIO(int, ungetc, (int c,FILE* f), (c,native_stream(f)))
STDIO(int, fputc, (int c,FILE* f), (c,native_stream(f)))
STDIO(int, fputs, (const char* s,FILE* f), (s,native_stream(f)))
int bridge_puts(const char* s){
    ErrnoScope error;FILE* stream=native_stream(guest_output);
    int result=::fputs(s,stream)<0?-1: ::fputc('\n',stream);
    cordial::complete_stream_error(stream,result<0);return result;
}
STDIO(int, feof, (FILE* f), (native_stream(f)))
STDIO(int, ferror, (FILE* f), (native_stream(f)))
STDIO(int, fileno, (FILE* f), (native_stream(f)))
STDIO(int, fseek, (FILE* f,long n,int mode), (native_stream(f),n,mode))
STDIO(int, fseeko, (FILE* f,off_t n,int mode), (native_stream(f),n,mode))
STDIO(long, ftell, (FILE* f), (native_stream(f)))
STDIO(off_t, ftello, (FILE* f), (native_stream(f)))
STDIO(int, setvbuf, (FILE* f,char* buffer,int mode,size_t n), (native_stream(f),buffer,mode,n))
#undef STDIO
void bridge_clearerr(FILE* f) { ErrnoScope error; ::clearerr(native_stream(f)); }
int bridge_vfprintf(FILE* f,const char* format,va_list a){return cordial::format_vfprintf(native_stream(f),format,a);}
int bridge_vprintf(const char* format,va_list a){return cordial::format_vfprintf(native_stream(guest_output),format,a);}
int bridge_vsnprintf(char* output,size_t size,const char* format,va_list a){return cordial::format_vsnprintf(output,size,format,a);}
int bridge_vsprintf(char* output,const char* format,va_list a){return cordial::format_vsprintf(output,format,a);}
int bridge_vasprintf(char** output,const char* format,va_list a){return cordial::format_vasprintf(output,format,a);}
int bridge_vsscanf(const char* input,const char* format,va_list a){return cordial::scan_vsscanf(input,format,a);}
int bridge_vfscanf(FILE* input,const char* format,va_list a){return cordial::scan_vfscanf(native_stream(input),format,a);}
int bridge_vscanf(const char* format,va_list a){return cordial::scan_vfscanf(native_stream(guest_input),format,a);}
#define VARIADIC(name,signature,last,call) int bridge_##name signature {va_list a;va_start(a,last);int result=call;va_end(a);return result;}
VARIADIC(sscanf,(const char* input,const char* format,...),format,bridge_vsscanf(input,format,a))
VARIADIC(fscanf,(FILE* input,const char* format,...),format,bridge_vfscanf(input,format,a))
VARIADIC(scanf,(const char* format,...),format,bridge_vscanf(format,a))
VARIADIC(fprintf,(FILE* f,const char* format,...),format,bridge_vfprintf(f,format,a))
VARIADIC(printf,(const char* format,...),format,bridge_vprintf(format,a))
VARIADIC(snprintf,(char* output,size_t size,const char* format,...),format,bridge_vsnprintf(output,size,format,a))
VARIADIC(sprintf,(char* output,const char* format,...),format,bridge_vsprintf(output,format,a))
VARIADIC(asprintf,(char** output,const char* format,...),format,bridge_vasprintf(output,format,a))
int bridge___vsnprintf_chk(char* output,size_t size,int,size_t available,const char* format,va_list a){
    if(size>available)std::abort();return bridge_vsnprintf(output,size,format,a);
}
int bridge___vsprintf_chk(char* output,int,size_t available,const char* format,va_list a){
    // The native libc rejects huge snprintf sizes; unknown compiler capacity
    // retains the ordinary sprintf contract. Known bounds always use snprintf.
    if(available==static_cast<size_t>(-1))return bridge_vsprintf(output,format,a);
    int result=bridge_vsnprintf(output,available,format,a);
    if(result>=0&&static_cast<size_t>(result)>=available)std::abort();
    return result;
}
VARIADIC(__snprintf_chk,(char* output,size_t size,int flags,size_t available,const char* format,...),format,bridge___vsnprintf_chk(output,size,flags,available,format,a))
VARIADIC(__sprintf_chk,(char* output,int flags,size_t available,const char* format,...),format,bridge___vsprintf_chk(output,flags,available,format,a))
#undef VARIADIC

}
namespace cordial {
Symbols stdio_symbols() {
    // Export the address of each pointer slot, not the FILE object address.
    return {
        {"stdin",&guest_input},{"stdout",&guest_output},{"stderr",&guest_errors},
        {"__sF",standard_streams},
#define STDIO_SYMBOL(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
#include "stdio_symbols.inc"
#undef STDIO_SYMBOL
    };
}
}
