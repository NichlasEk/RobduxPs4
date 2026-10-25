#include "providers.h"
#include "error.h"
#include <cstdio>
#include <sys/types.h>
#include <cerrno>
#include <cstring>
extern "C" int* cordial_guest_errno();
namespace {
// API 23+ Bionic x86-64 exposes opaque FILE pointers and pointer-valued
// standard-stream data symbols. All operations on these handles stay native;
// no Android FILE/fpos layout is fabricated or copied into SDK memory.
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
STDIO(FILE*, fopen, (const char* path,const char* mode), (path,mode))
STDIO(FILE*, fdopen, (int fd,const char* mode), (fd,mode))
STDIO(int, fclose, (FILE* f), (f))
STDIO(int, fflush, (FILE* f), (f))
STDIO(size_t, fread, (void* p,size_t s,size_t n,FILE* f), (p,s,n,f))
size_t bridge_fwrite(const void* p,size_t s,size_t n,FILE* f) {
    ErrnoScope error;
    size_t result=::fwrite(p,s,n,f);
#ifdef CORDIAL_ORBIS
    // Audited SDK __towrite sets F_ERR but omits errno for F_NOWR. This private
    // flag read is bound to the libc.a hash gate in orbis_executable; no guest
    // FILE layout is accessed. Preserve native error reports when present.
    if(s && result<n && !errno && ::ferror(f)) {
        unsigned flags;std::memcpy(&flags,f,sizeof(flags));
        errno=(flags&8) ? EBADF : EIO;
    }
#endif
    return result;
}
STDIO(char*, fgets, (char* p,int n,FILE* f), (p,n,f))
STDIO(int, fgetc, (FILE* f), (f))
STDIO(int, getc, (FILE* f), (f))
STDIO(int, ungetc, (int c,FILE* f), (c,f))
STDIO(int, fputc, (int c,FILE* f), (c,f))
STDIO(int, fputs, (const char* s,FILE* f), (s,f))
STDIO(int, puts, (const char* s), (s))
STDIO(int, feof, (FILE* f), (f))
STDIO(int, ferror, (FILE* f), (f))
STDIO(int, fileno, (FILE* f), (f))
STDIO(int, fseek, (FILE* f,long n,int mode), (f,n,mode))
STDIO(int, fseeko, (FILE* f,off_t n,int mode), (f,n,mode))
STDIO(long, ftell, (FILE* f), (f))
STDIO(off_t, ftello, (FILE* f), (f))
STDIO(int, setvbuf, (FILE* f,char* buffer,int mode,size_t n), (f,buffer,mode,n))
#undef STDIO
void bridge_clearerr(FILE* f) { ErrnoScope error; ::clearerr(f); }
}
namespace cordial {
Symbols stdio_symbols() {
    // Export the address of each pointer slot, not the FILE object address.
    static FILE* input=stdin;
    static FILE* output=stdout;
    static FILE* errors=stderr;
    return {
        {"stdin",&input},{"stdout",&output},{"stderr",&errors},
#define STDIO_SYMBOL(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
#include "stdio_symbols.inc"
#undef STDIO_SYMBOL
    };
}
}
