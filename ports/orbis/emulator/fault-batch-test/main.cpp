// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <bit>
#include <cassert>
#include <memory>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <fcntl.h>
#include <unistd.h>
#include "core/memory.h"
#include "video_core/renderer_vulkan/vk_rasterizer.h"
#include "video_core/buffer_cache/memory_tracker.h"
using namespace VideoCore;
constexpr u64 P=4096;
void check(u64 B){
 const u64 span=2*B;
 void* allocation=mmap(nullptr,2*span,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);assert(allocation!=MAP_FAILED);
 VAddr base=(reinterpret_cast<VAddr>(allocation)+span-1)&~VAddr(span-1);
 assert(base+span<(1ull<<40));
 Vulkan::Rasterizer rasterizer;rasterizer.Map(base,span);PageManager pages(&rasterizer);pages.OnGpuMap(base,span);
 auto tracker=std::make_unique<MemoryTracker>(pages);
 auto clean=[&](u64 a,u64 n){tracker->ForEachUploadRange(a,n,false,[](auto,auto){},[]{});};
 auto dirty=[&](u64 a){return tracker->IsRegionCpuModified(a,1);};
 auto no_flush=[] {std::abort();};
 for(bool batch:{false,true}){
  clean(base,span);tracker->InvalidateRegion(base+P+8,8,no_flush,batch?B:0);
  for(unsigned i=0;i<span/P;++i)assert(dirty(base+i*P)==(batch?i<B/P:i==1));
 }
 clean(base,span);
 tracker->ForEachUploadRange(base+2*P,P,true,[](auto,auto){},[]{});
 for(auto mode:{GpuReadbacksMode::Precise,GpuReadbacksMode::Disabled}){
  EmulatorSettings.mode=mode;clean(base+P,P);
  tracker->InvalidateRegion(base+P,8,no_flush,B);
  assert(dirty(base+P)&&!dirty(base)&&!dirty(base+2*P)&&!dirty(base+3*P));
  assert(tracker->IsRegionGpuModified(base+2*P,P));
 }
 EmulatorSettings.mode=GpuReadbacksMode::Precise;
 unsigned flushes=0;
 tracker->InvalidateRegion(base+2*P,8,[&]{
  ++flushes;assert(!dirty(base+2*P));
  tracker->UnmarkRegionAsGpuModified(base+2*P,P);
  tracker->MarkRegionAsCpuModified(base+2*P,P);
 },B);
 assert(flushes==1&&dirty(base+2*P)&&!dirty(base+3*P));
 clean(base,span);tracker->InvalidateRegion(base+B-4,8,no_flush,B);
 for(unsigned i=0;i<span/P;++i)assert(dirty(base+i*P)==(i==B/P-1||i==B/P));
 clean(base,span);tracker->InvalidateRegion(base+P,16,no_flush,B);
 for(unsigned i=0;i<span/P;++i)assert(dirty(base+i*P)==(i==1));
 // Refuse expansion when the GPU-dirty neighbour is at the far batch edge.
 clean(base,span);tracker->ForEachUploadRange(base+B-P,P,true,[](auto,auto){},[]{});
 tracker->InvalidateRegion(base+P,8,no_flush,B);
 assert(dirty(base+P)&&!dirty(base+B-P)&&tracker->IsRegionGpuModified(base+B-P,P));
 tracker->UnmarkRegionAsGpuModified(base+B-P,P);tracker->MarkRegionAsCpuModified(base+B-P,P);
 clean(base,span);tracker->InvalidateRegion(base+P,8,no_flush,1);
 assert(dirty(base+P)&&!dirty(base)); // Unsupported widths retain exact behaviour.
 // A second texture-like watcher survives removal of the buffer watcher.
 clean(base,B);pages.UpdatePageWatchers<true>(base+3*P,P);
 tracker->InvalidateRegion(base+P,8,no_flush,B);
 pages.UpdatePageWatchers<false>(base+3*P,P);
 // Removing the remaining watcher must not underflow, and bytes become writable.
 *reinterpret_cast<volatile unsigned char*>(base+3*P)=0x5a;
 tracker->MarkRegionAsCpuModified(base,span);
 // A retired GPU page replaced by an O_RDONLY file remains readonly when
 // the adjacent fault widens its buffer-state update across that address.
 char name[]="/tmp/cordial-batch-hole-XXXXXX";int fd=mkstemp(name);assert(fd>=0);
 assert(!ftruncate(fd,P));assert(!close(fd));fd=open(name,O_RDONLY);assert(fd>=0);assert(!unlink(name));
 void* hole=mmap(reinterpret_cast<void*>(base+2*P),P,PROT_READ,MAP_SHARED|MAP_FIXED,fd,0);
 assert(hole==reinterpret_cast<void*>(base+2*P));assert(!close(fd));
 rasterizer.mapped.subtract(decltype(rasterizer.mapped)::interval_type::right_open(base+2*P,base+3*P));
 clean(base,B);tracker->InvalidateRegion(base+P,8,no_flush,B);
 *reinterpret_cast<volatile unsigned char*>(base+P)=0x55;
 *reinterpret_cast<volatile unsigned char*>(base+3*P)=0x66;
 pid_t child=fork();assert(child>=0);
 if(!child){rlimit limit{0,0};setrlimit(RLIMIT_CORE,&limit);*static_cast<volatile unsigned char*>(hole)=1;_exit(0);}
 int status;assert(waitpid(child,&status,0)==child);assert(WIFSIGNALED(status)&&WTERMSIG(status)==SIGSEGV);
 assert(!munmap(allocation,2*span));
 std::printf("width=%llu\n",(unsigned long long)B);
 std::puts("PASS real MemoryTracker/PageManager: exact/batched clean ranges, dirty-neighbour refusal, readback fallback, boundary/large requests, overlapping watcher, readonly hole");
}

int main(){check(16384);check(65536);}
