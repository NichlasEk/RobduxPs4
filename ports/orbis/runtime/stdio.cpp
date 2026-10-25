#include "providers.h"
#include "error.h"
#include "paths.h"
#include <cstdio>
#include <sys/types.h>
#include <cerrno>
#include <cstring>
extern "C" int* cordial_guest_errno();
namespace {
// Old Android headers compute &__sF[index] with a 152-byte x86-64 stride.
// These opaque identities are translated at every public FILE-taking boundary;
// their storage is never interpreted as a native SDK FILE.
struct alignas(8) LegacyFile { unsigned char opaque[152]; };
static LegacyFile standard_streams[3]{};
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
STDIO(FILE*, fdopen, (int fd,const char* mode), (fd,mode))
STDIO(int, fclose, (FILE* f), (native_stream(f)))
STDIO(int, fflush, (FILE* f), (native_stream(f)))
STDIO(size_t, fread, (void* p,size_t s,size_t n,FILE* f), (p,s,n,native_stream(f)))
size_t bridge_fwrite(const void* p,size_t s,size_t n,FILE* f) {
    ErrnoScope error;
    f=native_stream(f);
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
STDIO(char*, fgets, (char* p,int n,FILE* f), (p,n,native_stream(f)))
STDIO(int, fgetc, (FILE* f), (native_stream(f)))
STDIO(int, getc, (FILE* f), (native_stream(f)))
STDIO(int, ungetc, (int c,FILE* f), (c,native_stream(f)))
STDIO(int, fputc, (int c,FILE* f), (c,native_stream(f)))
STDIO(int, fputs, (const char* s,FILE* f), (s,native_stream(f)))
STDIO(int, puts, (const char* s), (s))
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
}
namespace cordial {
Symbols stdio_symbols() {
    // Export the address of each pointer slot, not the FILE object address.
    static FILE* input=reinterpret_cast<FILE*>(&standard_streams[0]);
    static FILE* output=reinterpret_cast<FILE*>(&standard_streams[1]);
    static FILE* errors=reinterpret_cast<FILE*>(&standard_streams[2]);
    return {
        {"stdin",&input},{"stdout",&output},{"stderr",&errors},
        {"__sF",standard_streams},
#define STDIO_SYMBOL(name) {#name,reinterpret_cast<void*>(&bridge_##name)},
#include "stdio_symbols.inc"
#undef STDIO_SYMBOL
    };
}
}
