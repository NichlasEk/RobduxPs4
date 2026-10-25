#include "providers.h"
#include "error.h"
#include "../vm.h"
#include <sys/mman.h>
#include <cerrno>
#include <cstdint>
#include <limits>
extern "C" int* cordial_guest_errno();
namespace {
constexpr size_t page=CORDIAL_ORBIS_PAGE_SIZE;
static_assert(PROT_READ==1 && PROT_WRITE==2 && PROT_EXEC==4,"Android/native protection bits");
struct Error {
    int saved=errno;
    Error(){errno=0;}
    ~Error(){errno=saved;}
    void failed(){*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);}
};
int reject(int error){*cordial_guest_errno()=error;return -1;}
bool rounded(size_t length,size_t& bytes) {
    if(!length || length>std::numeric_limits<size_t>::max()-(page-1))return false;
    bytes=(length+page-1)&~(page-1);return true;
}
bool aligned(const void* address){return !(reinterpret_cast<uintptr_t>(address)&(page-1));}
void* guest_mmap(void* address,size_t length,int protection,int flags,int fd,int64_t offset) {
    constexpr int shared=1,priv=2,fixed=0x10,anon=0x20,noreserve=0x4000;
    size_t bytes;
    if(!rounded(length,bytes) || (protection&~7) || offset<0 || (offset&(page-1)) ||
       ((flags&3)!=priv && (flags&3)!=shared) || ((flags&fixed)&&!aligned(address))) {
        reject(22);return MAP_FAILED;
    }
    // The loader's eager private copy cannot implement general file mappings.
    // Keep these unavailable until COW/shared writeback have their own proof.
    if((flags&~(priv|shared|fixed|anon|noreserve)) || !(flags&anon) || (flags&shared)) {
        reject(95);return MAP_FAILED;
    }
    if((flags&fixed)&&reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes){reject(22);return MAP_FAILED;}
    int native=MAP_PRIVATE|MAP_ANONYMOUS;
    if(flags&fixed)native|=MAP_FIXED;
    Error error;
    void* result;
#ifdef CORDIAL_ORBIS
    // NORESERVE is an allocation hint; success still requires native allocation.
    result=::mmap(address,bytes,protection,native,-1,0);
#else
    if(flags&fixed)result=::mmap(address,bytes,protection,native,-1,0);
    else {
        // Linux's 4 KiB placement must not leak into the 16 KiB guest ABI.
        // Reserve extra space and replace only pages owned by this reservation.
        if(bytes>std::numeric_limits<size_t>::max()-page){reject(22);return MAP_FAILED;}
        size_t reserve=bytes+page;
        void* base=::mmap(address,reserve,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(base==MAP_FAILED){error.failed();return MAP_FAILED;}
        uintptr_t start=reinterpret_cast<uintptr_t>(base);
        uintptr_t target=(start+page-1)&~(page-1);
        result=::mmap(reinterpret_cast<void*>(target),bytes,protection,native|MAP_FIXED,-1,0);
        if(result==MAP_FAILED){int saved=errno;::munmap(base,reserve);errno=saved;error.failed();return result;}
        size_t prefix=target-start,suffix=reserve-prefix-bytes;
        if(prefix)::munmap(base,prefix);
        if(suffix)::munmap(reinterpret_cast<void*>(target+bytes),suffix);
    }
#endif
    if(result==MAP_FAILED)error.failed();
    return result;
}
int guest_munmap(void* address,size_t length) {
    size_t bytes;
    if(!aligned(address)||!rounded(length,bytes)||reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes)return reject(22);
    Error error;int result=::munmap(address,bytes);if(result<0)error.failed();return result;
}
int guest_mprotect(void* address,size_t length,int protection) {
    if(!aligned(address)||(protection&~7))return reject(22);
    // A zero-length interval changes no pages.
    if(!length)return 0;
    size_t bytes;if(!rounded(length,bytes)||reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes)return reject(22);
    Error error;int result=::mprotect(address,bytes,protection);if(result<0)error.failed();return result;
}
}
namespace cordial {
Symbols mapping_symbols(){return {
    {"mmap",reinterpret_cast<void*>(&guest_mmap)},
    {"munmap",reinterpret_cast<void*>(&guest_munmap)},
    {"mprotect",reinterpret_cast<void*>(&guest_mprotect)}
};}
}
