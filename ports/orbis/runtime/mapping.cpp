#include "providers.h"
#include "error.h"
#include "direct_backing.h"
#ifdef CORDIAL_ORBIS
#include <orbis/libkernel.h>
#endif
#include "../vm.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdint>
#include <limits>
#include <vector>
#include <mutex>
#include <algorithm>
#include <cstring>
#include <new>
#include <cstdlib>
#include <atomic>
#include <cstdio>
extern "C" int* cordial_guest_errno();
namespace {
std::atomic<FILE*> mapping_report{nullptr};
std::atomic<bool> direct_enabled{false};
cordial::DirectBacking direct_backing;
#ifdef CORDIAL_ORBIS
void release_backing(cordial::DirectRemoval& plan){
    if(!direct_backing.commit(plan,[](uint64_t physical,size_t bytes){return sceKernelReleaseDirectMemory(physical,bytes)==0;})){
        std::fprintf(stderr,"FATAL direct backing release failed after virtual mutation\n");std::abort();
    }
}
#endif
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
void* raw_mmap(void* address,size_t length,int protection,int flags,int fd,int64_t offset) {
    // Diagnostic only; never changes allocation size, flags or errno.
    if(length>=256u*1024u*1024u){
        int saved=errno;int guest_saved=*cordial_guest_errno();
        if(auto* report=mapping_report.load())std::fprintf(report,"GUEST mmap large bytes=%zu protection=%d flags=0x%x\n",length,protection,flags);
        errno=saved;*cordial_guest_errno()=guest_saved;
    }
    constexpr int shared=1,priv=2,fixed=0x10,anon=0x20,noreserve=0x4000;
    size_t bytes;
    if(!rounded(length,bytes) || (protection&~7) || offset<0 || (offset&(page-1)) ||
       ((flags&3)!=priv && (flags&3)!=shared) || ((flags&fixed)&&!aligned(address))) {
        reject(22);return MAP_FAILED;
    }
    // Shared cache files use kernel mappings so aliases and file writes stay coherent.
    // Private and fixed file mappings remain outside the supported contract.
    if(!(flags&anon)&&(flags&3)==shared&&!(flags&~(shared|noreserve))&&!(protection&PROT_EXEC)){
        Error error;struct stat info{};
        if(::fstat(fd,&info)<0){error.failed();return MAP_FAILED;}
        if(!S_ISREG(info.st_mode)){reject(19);return MAP_FAILED;}
        int access=::fcntl(fd,F_GETFL);
        if(access<0){error.failed();return MAP_FAILED;}
        if((access&O_ACCMODE)==O_WRONLY || ((protection&PROT_WRITE)&&(access&O_ACCMODE)!=O_RDWR)){
            reject(13);return MAP_FAILED;
        }
#ifdef CORDIAL_ORBIS
        void* mapped=::mmap(address,bytes,protection,MAP_SHARED,fd,offset);
#else
        if(bytes>SIZE_MAX-page){reject(12);return MAP_FAILED;}
        void* reserve=::mmap(nullptr,bytes+page,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(reserve==MAP_FAILED){error.failed();return MAP_FAILED;}
        uintptr_t first=reinterpret_cast<uintptr_t>(reserve),base=(first+page-1)&~(page-1);
        void* mapped=::mmap(reinterpret_cast<void*>(base),bytes,protection,MAP_SHARED|MAP_FIXED,fd,offset);
        if(mapped==MAP_FAILED){int saved=errno;::munmap(reserve,bytes+page);errno=saved;error.failed();return MAP_FAILED;}
        if(base>first)::munmap(reserve,base-first);
        size_t suffix=page-(base-first);if(suffix)::munmap(reinterpret_cast<void*>(base+bytes),suffix);
#endif
        if(mapped==MAP_FAILED)error.failed();
        else {
            static std::atomic<unsigned> mapped_count{0};
            unsigned event=mapped_count.fetch_add(1,std::memory_order_relaxed)+1;
            if(event<=16 || !(event&(event-1)))if(auto* report=mapping_report.load())
                std::fprintf(report,"FILE mmap shared event=%u bytes=%zu offset=%lld protection=%d\n",event,bytes,(long long)offset,protection);
        }
        return mapped;
    }
    // The loader's eager private copy cannot implement general file mappings.
    // Keep these unavailable until COW/shared writeback have their own proof.
    if((flags&~(priv|shared|fixed|anon|noreserve)) || !(flags&anon) || (flags&shared)) {
        // Numeric boundary evidence only: no filenames or mapped contents.
        static std::atomic<unsigned> rejected{0};
        unsigned event=rejected.fetch_add(1,std::memory_order_relaxed)+1;
        if(event<=16 || !(event&(event-1)))if(auto* report=mapping_report.load()){
            int saved=errno;
            std::fprintf(report,"BOUNDARY mmap unsupported event=%u bytes=%zu protection=%d flags=0x%x file_backed=%d shared=%d errno=95\n",event,bytes,protection,flags,!(flags&anon),!!(flags&shared));
            errno=saved;
        }
        reject(95);return MAP_FAILED;
    }
    if((flags&fixed)&&reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes){reject(22);return MAP_FAILED;}
    int native=MAP_PRIVATE|MAP_ANONYMOUS;
    if(flags&fixed)native|=MAP_FIXED;
    Error error;
    void* result;
#ifdef CORDIAL_ORBIS
    // Explicit opt-in: real direct backing, not a NoAccess reservation.
    // Medium client heaps also exceed the flexible pool after sign-in.
    if(direct_enabled.load()&&!(flags&fixed)&&bytes>=64u*1024u&&!(protection&PROT_EXEC)){
        direct_backing.reserve_add();off_t physical=0;
        // Anonymous guest CPU data needs cached reads, like the native heap.
        auto rc=sceKernelAllocateDirectMemory(0,sceKernelGetDirectMemorySize(),bytes,page,ORBIS_KERNEL_WB_ONION,&physical);
        if(rc){*cordial_guest_errno()=cordial::guest_error(rc);return MAP_FAILED;}
        result=address;rc=sceKernelMapDirectMemory(&result,bytes,3,0,physical,page);
        if(rc){if(sceKernelReleaseDirectMemory(physical,bytes))std::abort();*cordial_guest_errno()=cordial::guest_error(rc);return MAP_FAILED;}
        std::memset(result,0,bytes); // Direct pages do not promise anonymous zero-fill.
        if(protection!=3&&::mprotect(result,bytes,protection)<0){
            error.failed();if(::munmap(result,bytes)||sceKernelReleaseDirectMemory(physical,bytes))std::abort();return MAP_FAILED;
        }
        direct_backing.add(reinterpret_cast<uintptr_t>(result),bytes,physical);
        if(auto* report=mapping_report.load())std::fprintf(report,"DIRECT mmap bytes=%zu live_backing=%llu\n",bytes,(unsigned long long)direct_backing.bytes());
        return result;
    }
    cordial::DirectRemoval replaced;
    if(flags&fixed)replaced=direct_backing.prepare(reinterpret_cast<uintptr_t>(address),reinterpret_cast<uintptr_t>(address)+bytes);
    result=::mmap(address,bytes,protection,native,-1,0);
    if(result!=MAP_FAILED&&(flags&fixed))release_backing(replaced);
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
int raw_munmap(void* address,size_t length) {
    size_t bytes;
    if(!aligned(address)||!rounded(length,bytes)||reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes)return reject(22);
    Error error;
#ifdef CORDIAL_ORBIS
    auto removed=direct_backing.prepare(reinterpret_cast<uintptr_t>(address),reinterpret_cast<uintptr_t>(address)+bytes);
#endif
    int result=::munmap(address,bytes);
    if(result<0)error.failed();
#ifdef CORDIAL_ORBIS
    else release_backing(removed);
#endif
    return result;
}
int raw_mprotect(void* address,size_t length,int protection) {
    if(!aligned(address)||(protection&~7))return reject(22);
    // A zero-length interval changes no pages.
    if(!length)return 0;
    size_t bytes;if(!rounded(length,bytes)||reinterpret_cast<uintptr_t>(address)>UINTPTR_MAX-bytes)return reject(22);
    Error error;int result=::mprotect(address,bytes,protection);if(result<0)error.failed();return result;
}

// Only mappings created through this provider may be resized. Loader-owned and
// native-runtime memory must never be inferred from a guessed page permission.
struct Region {uintptr_t begin,end;int protection;uint64_t owner;unsigned lock=0;bool file_backed=false;bool file_writable=false;}; // 0 unlocked, 1 locked, 2 uncertain after native failure
std::vector<Region> regions;
std::mutex mapping_mutex;
uint64_t next_owner=1;
void normalise(std::vector<Region>& result) {
    std::sort(result.begin(),result.end(),[](const Region& a,const Region& b){return a.begin<b.begin;});
    size_t count=0;
    for(auto r:result){
        if(count&&result[count-1].end==r.begin&&result[count-1].owner==r.owner&&result[count-1].protection==r.protection&&result[count-1].lock==r.lock&&result[count-1].file_backed==r.file_backed&&result[count-1].file_writable==r.file_writable)result[count-1].end=r.end;
        else result[count++]=r;
    }
    result.resize(count);
}
void edit(std::vector<Region>& result,uintptr_t begin,uintptr_t end,bool protect,int protection,uint64_t owner=0,bool file_backed=false,bool file_writable=false) {
    // Callers reserve before changing native memory, so this cannot allocate.
    for(auto r:regions){
        if(r.end<=begin||r.begin>=end){result.push_back(r);continue;}
        if(r.begin<begin)result.push_back({r.begin,begin,r.protection,r.owner,r.lock,r.file_backed,r.file_writable});
        if(protect)result.push_back({std::max(r.begin,begin),std::min(r.end,end),protection,r.owner,r.lock,r.file_backed,r.file_writable});
        if(r.end>end)result.push_back({end,r.end,r.protection,r.owner,r.lock,r.file_backed,r.file_writable});
    }
    if(owner)result.push_back({begin,end,protection,owner,0,file_backed,file_writable});
    normalise(result);
}
template<class F,class T>T guarded(F action,T failure) {
    Error error;
    std::lock_guard<std::mutex> lock(mapping_mutex);
    try{return action();}catch(const std::bad_alloc&){reject(12);return failure;}
}
void* guest_mmap(void* address,size_t length,int protection,int flags,int fd,int64_t offset) {
    return guarded([&]() -> void* {
        std::vector<Region> updated;updated.reserve(regions.size()+3);
        if(!next_owner){reject(12);return MAP_FAILED;}
        void* result=raw_mmap(address,length,protection,flags,fd,offset);
        if(result==MAP_FAILED)return result;
        size_t bytes;rounded(length,bytes);uintptr_t begin=reinterpret_cast<uintptr_t>(result);
        edit(updated,begin,begin+bytes,false,protection,next_owner++,!(flags&0x20),bool(protection&PROT_WRITE));
        regions.swap(updated);return result;
    },MAP_FAILED);
}
int guest_munmap(void* address,size_t length) {
    return guarded([&](){
        std::vector<Region> updated;updated.reserve(regions.size()+3);
        int result=raw_munmap(address,length);if(result<0)return result;
        size_t bytes;rounded(length,bytes);uintptr_t begin=reinterpret_cast<uintptr_t>(address);
        edit(updated,begin,begin+bytes,false,0);regions.swap(updated);return 0;
    },-1);
}
int guest_mprotect(void* address,size_t length,int protection) {
    return guarded([&](){
        std::vector<Region> updated;updated.reserve(regions.size()+3);
        size_t bytes;uintptr_t begin=reinterpret_cast<uintptr_t>(address);
        if(!length||!aligned(address)||(protection&~7)||!rounded(length,bytes)||begin>UINTPTR_MAX-bytes)
            return raw_mprotect(address,length,protection);

        for(auto r:regions)if(r.file_backed&&!r.file_writable&&r.begin<begin+bytes&&r.end>begin&&protection!=PROT_READ&&protection!=PROT_NONE)return reject(95);
        int result=raw_mprotect(address,length,protection);
        if(result<0){
            // Linux can protect an initial VMA and then fail at a hole. Restore
            // tracked pages so later remaps never inherit stale permissions.
            int saved=*cordial_guest_errno();
            for(auto r:regions){
                uintptr_t first=std::max(begin,r.begin),last=std::min(begin+bytes,r.end);
                if(first<last&&raw_mprotect(reinterpret_cast<void*>(first),last-first,r.protection)<0)std::abort();
            }
            *cordial_guest_errno()=saved;return result;
        }
        edit(updated,begin,begin+bytes,true,protection);regions.swap(updated);return 0;
    },-1);
}
int memory_lock(const void* address,size_t length,bool unlock){
    return guarded([&](){
        uintptr_t input=reinterpret_cast<uintptr_t>(address),begin=input&~uintptr_t(page-1);
        size_t offset=input-begin,bytes;
        if(length>SIZE_MAX-offset)return reject(22);
        if(length+offset==0)bytes=0;
        else if(!rounded(length+offset,bytes))return reject(22);
        if(begin>UINTPTR_MAX-bytes)return reject(22);
        uintptr_t end=begin+bytes;
        std::vector<Region> updated;updated.reserve(regions.size()+3);
        int rc=unlock?::munlock(reinterpret_cast<void*>(begin),bytes) : ::mlock(reinterpret_cast<void*>(begin),bytes);
        int native_error=errno;
        for(auto r:regions){
            if(!bytes||r.end<=begin||r.begin>=end){updated.push_back(r);continue;}
            if(r.begin<begin)updated.push_back({r.begin,begin,r.protection,r.owner,r.lock,r.file_backed,r.file_writable});
            // Native failures can leave a prefix changed. Keep uncertain
            // pages protected against discard until a successful lock/unlock.
            unsigned state=rc==0?(unlock?0:1):(unlock?(r.lock?2:0):(r.lock==1?1:2));
            updated.push_back({std::max(r.begin,begin),std::min(r.end,end),r.protection,r.owner,state,r.file_backed,r.file_writable});
            if(r.end>end)updated.push_back({end,r.end,r.protection,r.owner,r.lock,r.file_backed,r.file_writable});
        }
        normalise(updated);regions.swap(updated);
        if(rc<0){errno=native_error;*cordial_guest_errno()=cordial::guest_error(errno?errno:EIO,false);}
        return rc;
    },-1);
}
int guest_mlock(const void* address,size_t length){return memory_lock(address,length,false);}
int guest_munlock(const void* address,size_t length){return memory_lock(address,length,true);}
int guest_msync(void* address,size_t length,int flags){
    return guarded([&](){
        constexpr int async=1,invalidate=2,sync=4;
        if((flags&~7)||((flags&async)&&(flags&sync))||!aligned(address))return reject(22);
        if(!length)return 0;
        size_t bytes;uintptr_t begin=reinterpret_cast<uintptr_t>(address);
        if(!rounded(length,bytes)||begin>UINTPTR_MAX-bytes)return reject(12);
        uintptr_t end=begin+bytes,cursor=begin;bool hole=false,file_backed=false;
        for(auto r:regions){
            if(r.end<=begin||r.begin>=end)continue;
            if(r.begin>cursor){if(flags==async)return reject(12);hole=true;}
            file_backed|=r.file_backed;
            if((flags&invalidate)&&r.lock)return reject(16);
            cursor=std::min(end,r.end);
        }
        if(hole||cursor!=end)return reject(12);
        if(file_backed){
            Error error;
            int result=::msync(address,bytes,flags);
            if(result<0)error.failed();
            return result;
        }
        // These regions are private anonymous mappings. There is no
        // backing file to flush or invalidate; do not call the emulator's
        // unconditional-success msync stub or infer ownership of foreign pages.
        return 0;
    },-1);
}
int guest_madvise(void* address,size_t length,int advice){
    return guarded([&](){
        if(!aligned(address))return reject(22);
        if(advice!=4&&advice!=8){
            // Other valid Linux policies need a backend of their own.
            if((advice>=0&&advice<=3)||(advice>=9&&advice<=25)||advice==100||advice==101)return reject(95);
            return reject(22);
        }
        if(!length)return 0;
        size_t bytes;uintptr_t begin=reinterpret_cast<uintptr_t>(address);
        if(!rounded(length,bytes)||begin>UINTPTR_MAX-bytes)return reject(22);
        const uintptr_t end=begin+bytes;uintptr_t cursor=begin;
        // Never replace loader/native memory by guessing its mapping type.
        // Preflight the entire interval before dropping any owned pages.
        for(auto r:regions){
            if(r.end<=begin||r.begin>=end)continue;
            if(r.file_backed)return reject(95);
            if(r.lock)return reject(22);
            if(r.begin>cursor)return reject(12);
            cursor=std::min(end,r.end);
        }
        if(cursor!=end)return reject(12);
        for(auto r:regions){
            uintptr_t first=std::max(begin,r.begin),last=std::min(end,r.end);
            if(first>=last)continue;
            // DONTNEED requires fresh zero pages for private anonymous memory.
            // FREE permits immediate reclamation. Preserve each segment's
            // protection and logical owner; later writes are never discarded.
            void* target=reinterpret_cast<void*>(first);
#ifdef CORDIAL_ORBIS
            if(direct_backing.covers(first,last)){
                // MADV_FREE permits retaining pages/data until memory pressure.
                // DONTNEED must read as zero, but need not change physical type.
                // Replacing these pages through mmap would migrate the heap
                // from direct into the much smaller flexible pool.
                if(advice==8)continue;
                Error error;
                const bool change=(r.protection&3)!=3;
                if(change&&::mprotect(target,last-first,3)<0){error.failed();return -1;}
                std::memset(target,0,last-first);
                if(change&&::mprotect(target,last-first,r.protection)<0){
                    // Never report success with changed access rights.
                    std::fprintf(stderr,"FATAL discard protection restore failed\n");std::abort();
                }
                continue;
            }
#endif
            if(raw_mmap(target,last-first,r.protection,2|0x20|0x10,-1,0)==MAP_FAILED)return -1;
        }
        return 0;
    },-1);
}
void* guest_mremap(void* address,size_t old_length,size_t new_length,int flags,...) {
    return guarded([&]() -> void* {
        constexpr int maymove=1,fixed=2,dontunmap=4;
        size_t old_bytes,new_bytes;uintptr_t begin=reinterpret_cast<uintptr_t>(address);
        if((flags&~(maymove|fixed|dontunmap)) || ((flags&(fixed|dontunmap))&&!(flags&maymove)) ||
           !aligned(address)||!rounded(new_length,new_bytes)) {reject(22);return MAP_FAILED;}
        if(!old_length || (flags&(fixed|dontunmap))){reject(95);return MAP_FAILED;}
        if(!rounded(old_length,old_bytes)||begin>UINTPTR_MAX-old_bytes){reject(22);return MAP_FAILED;}
        uintptr_t end=begin+old_bytes,cursor=begin;uint64_t owner=0;
        std::vector<Region> source;source.reserve(regions.size());
        for(auto r:regions){
            if(r.end<=begin||r.begin>=end)continue;
            if(r.begin>cursor || (owner&&owner!=r.owner)){reject(14);return MAP_FAILED;}
            if(r.file_backed){reject(95);return MAP_FAILED;}
            owner=r.owner;r.begin=std::max(r.begin,begin);r.end=std::min(r.end,end);
            source.push_back(r);cursor=r.end;
        }
        if(cursor!=end||source.empty()){reject(14);return MAP_FAILED;}
        if(new_bytes==old_bytes)return address;
        std::vector<Region> updated;updated.reserve(regions.size()+source.size()+4);
        if(new_bytes<old_bytes){
            if(raw_munmap(reinterpret_cast<void*>(begin+new_bytes),old_bytes-new_bytes)<0)return MAP_FAILED;
            edit(updated,begin+new_bytes,end,false,0);regions.swap(updated);return address;
        }
        for(auto r:source)if(r.lock==2){reject(11);return MAP_FAILED;}
        if(begin<=UINTPTR_MAX-new_bytes){
            // A hint can allocate elsewhere, but must never overwrite a live
            // neighbour. Accept in-place growth only if the returned tail agrees.
            void* tail=::mmap(reinterpret_cast<void*>(end),new_bytes-old_bytes,source.back().protection,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
            if(tail==reinterpret_cast<void*>(end)){
                if(source.back().lock&&::mlock(tail,new_bytes-old_bytes)<0){
                    int e=errno;::munmap(tail,new_bytes-old_bytes);*cordial_guest_errno()=e==ENOMEM?11:cordial::guest_error(e?e:EIO,false);return MAP_FAILED;
                }
                updated=regions;updated.push_back({end,begin+new_bytes,source.back().protection,owner,source.back().lock});
                normalise(updated);regions.swap(updated);return address;
            }
            if(tail!=MAP_FAILED)::munmap(tail,new_bytes-old_bytes);
        }
        if(!(flags&maymove)){reject(12);return MAP_FAILED;}
        void* destination=raw_mmap(nullptr,new_bytes,PROT_READ|PROT_WRITE,2|0x20,-1,0);
        if(destination==MAP_FAILED)return destination;
        uintptr_t target=reinterpret_cast<uintptr_t>(destination);
        auto discard=[&](){int saved=*cordial_guest_errno();try{if(raw_munmap(destination,new_bytes)<0)std::abort();}catch(...){std::abort();}*cordial_guest_errno()=saved;return MAP_FAILED;};
        for(auto r:source){
            bool readable=r.protection&PROT_READ;
            if(!readable&&raw_mprotect(reinterpret_cast<void*>(r.begin),r.end-r.begin,r.protection|PROT_READ)<0)return discard();
            std::memcpy(reinterpret_cast<void*>(target+r.begin-begin),reinterpret_cast<void*>(r.begin),r.end-r.begin);
            // Failure to restore an originally inaccessible page cannot safely
            // be reported as an ordinary failed remap with unchanged source.
            if(!readable&&raw_mprotect(reinterpret_cast<void*>(r.begin),r.end-r.begin,r.protection)<0)std::abort();
            if(raw_mprotect(reinterpret_cast<void*>(target+r.begin-begin),r.end-r.begin,r.protection)<0)return discard();
        }
        if(raw_mprotect(reinterpret_cast<void*>(target+old_bytes),new_bytes-old_bytes,source.back().protection)<0)return discard();
        for(auto r:source)if(r.lock&&::mlock(reinterpret_cast<void*>(target+r.begin-begin),r.end-r.begin)<0){
            *cordial_guest_errno()=errno==ENOMEM?11:cordial::guest_error(errno?errno:EIO,false);return discard();
        }
        if(source.back().lock&&::mlock(reinterpret_cast<void*>(target+old_bytes),new_bytes-old_bytes)<0){
            *cordial_guest_errno()=errno==ENOMEM?11:cordial::guest_error(errno?errno:EIO,false);return discard();
        }
        try{if(raw_munmap(address,old_bytes)<0)return discard();}catch(...){discard();throw;}
        edit(updated,begin,end,false,0);
        for(auto r:source)updated.push_back({target+r.begin-begin,target+r.end-begin,r.protection,owner,r.lock});
        updated.push_back({target+old_bytes,target+new_bytes,source.back().protection,owner,source.back().lock});
        normalise(updated);regions.swap(updated);return destination;
    },MAP_FAILED);
}

}
namespace cordial {
Symbols mapping_symbols(){return {
    {"mmap",reinterpret_cast<void*>(&guest_mmap)},
    {"madvise",reinterpret_cast<void*>(&guest_madvise)},
    {"msync",reinterpret_cast<void*>(&guest_msync)},
    {"mlock",reinterpret_cast<void*>(&guest_mlock)},{"munlock",reinterpret_cast<void*>(&guest_munlock)},
    {"mremap",reinterpret_cast<void*>(&guest_mremap)},
    {"munmap",reinterpret_cast<void*>(&guest_munmap)},
    {"mprotect",reinterpret_cast<void*>(&guest_mprotect)}
};}
}

namespace cordial { void trace_large_mappings(FILE* report){mapping_report.store(report);} }

namespace cordial {
void enable_direct_mappings(bool enabled){direct_enabled.store(enabled);}
uint64_t direct_mapping_bytes(){std::lock_guard<std::mutex> lock(mapping_mutex);return direct_backing.bytes();}
}
