#include "providers.h"
#include "diagnostic_report.h"
#include <cstdlib>
#include <cerrno>
#include <cstdint>
#include <malloc.h>
#include <mutex>
#include <unordered_set>
#include <new>
extern "C" int* cordial_guest_errno();
struct AndroidMallinfo {size_t arena,ordblks,smblks,hblks,hblkhd,usmblks,fsmblks,uordblks,fordblks,keepcost;};
static_assert(sizeof(AndroidMallinfo)==80 && alignof(AndroidMallinfo)==8,"Android mallinfo ABI");
extern "C" {
void* create_mspace(size_t,int);
void* mspace_malloc(void*,size_t);
void* mspace_calloc(void*,size_t,size_t);
void* mspace_realloc(void*,void*,size_t);
void mspace_free(void*,void*);
size_t mspace_usable_size(const void*);
AndroidMallinfo mspace_mallinfo(void*);
}
namespace {
std::mutex heap_mutex;
void* heap;
std::unordered_set<void*> owned;
size_t ownership_insertions;
struct Error {int saved=errno;~Error(){errno=saved;}};
void* failed(){*cordial_guest_errno()=12;return nullptr;}
bool initialise(){if(!heap)heap=create_mspace(0,0);return heap;}
void* remember(void* p){
    if(!p)return failed();
    try{owned.insert(p);++ownership_insertions;}catch(const std::bad_alloc&){mspace_free(heap,p);return failed();}
    return p;
}
void* guest_malloc(size_t size){Error saved;std::lock_guard<std::mutex> lock(heap_mutex);if(!initialise())return failed();return remember(mspace_malloc(heap,size));}
void* guest_calloc(size_t count,size_t size){
    Error saved;if(size && count>SIZE_MAX/size)return failed();
    std::lock_guard<std::mutex> lock(heap_mutex);if(!initialise())return failed();return remember(mspace_calloc(heap,count,size));
}
void guest_heap_free(void* p){
    Error saved;if(!p)return;
    std::lock_guard<std::mutex> lock(heap_mutex);
    if(owned.erase(p))mspace_free(heap,p);else std::free(p);
}
void* guest_realloc(void* p,size_t size){
    if(!p)return guest_malloc(size);
    if(!size){guest_heap_free(p);return nullptr;}
    Error saved;std::lock_guard<std::mutex> lock(heap_mutex);
    auto entry=owned.find(p);
    if(entry==owned.end()){void* next=std::realloc(p,size);return next?next:failed();}
    void* next=mspace_realloc(heap,p,size);if(!next)return failed();
    // Reuse the existing registry node: failure must never destroy the old
    // allocation merely because bookkeeping needs another allocation.
    if(next!=p){auto node=owned.extract(entry);node.value()=next;owned.insert(std::move(node));}
    return next;
}
size_t guest_usable(const void* p){
    Error saved;if(!p)return 0;
    std::lock_guard<std::mutex> lock(heap_mutex);
    return owned.count(const_cast<void*>(p))?mspace_usable_size(p) : ::malloc_usable_size(const_cast<void*>(p));
}
AndroidMallinfo guest_mallinfo(){Error saved;std::lock_guard<std::mutex> lock(heap_mutex);return heap?mspace_mallinfo(heap):AndroidMallinfo{};}
}
namespace cordial {
void heap_bookkeeping_report(FILE* out){
    size_t insertions,live;
    {std::lock_guard<std::mutex> lock(heap_mutex);insertions=ownership_insertions;live=owned.size();}
    diagnostic_report(out,"HEAP bookkeeping owned_insertions=%zu owned_live=%zu\n",insertions,live);
}
Symbols heap_symbols(){return {{"malloc",reinterpret_cast<void*>(&guest_malloc)},
    {"calloc",reinterpret_cast<void*>(&guest_calloc)},
    {"realloc",reinterpret_cast<void*>(&guest_realloc)},
    {"free",reinterpret_cast<void*>(&guest_heap_free)},
    {"malloc_usable_size",reinterpret_cast<void*>(&guest_usable)},
    {"mallinfo",reinterpret_cast<void*>(&guest_mallinfo)}};}
}
