/* Link the real Vulkan retirement implementation; mock only driver destruction. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ps4gl/ps4gl.h"
#include "ps4gl/ps4gl-snapshot-pool.h"
#include "ps4gl/ps4gl-packed-vulkan.h"
#define H(t,n) ((t)(uintptr_t)(n))
static PS4GLContext ctx;
static PS4GLRecordingResources a,before;
static unsigned destroyed[32],cpu_frees;
void ps4glBufferFree(void* p){if(p){++cpu_frees;free(p);}}
#define DESTROY(name,type) VKAPI_ATTR void VKAPI_CALL name(VkDevice d,type h,const VkAllocationCallbacks* a){(void)d;(void)a;unsigned n=(unsigned)(uintptr_t)h;assert(n<32);++destroyed[n];}
DESTROY(vkDestroyBuffer,VkBuffer)
DESTROY(vkFreeMemory,VkDeviceMemory)
DESTROY(vkDestroyImage,VkImage)
DESTROY(vkDestroyImageView,VkImageView)
DESTROY(vkDestroyFramebuffer,VkFramebuffer)
DESTROY(vkDestroySampler,VkSampler)
DESTROY(vkDestroyDescriptorPool,VkDescriptorPool)
DESTROY(vkDestroyQueryPool,VkQueryPool)
VKAPI_ATTR void VKAPI_CALL vkUnmapMemory(VkDevice d,VkDeviceMemory m){(void)d;(void)m;}
int main(void){
 ctx.command=H(VkCommandBuffer,1);ctx.detached_recordings=1;ctx.texture_cache_epoch=1;
 ctx.upload_sample_count=7;ctx.upload_sample_frame_bytes=91;ctx.allocation_failure="active B";
 ctx.texture_snapshot_uploads=17;ctx.texture_snapshot_reuses=23;
 ctx.recording.snapshots=calloc(1,sizeof(PS4GLSnapshot));ctx.recording.snapshot_count=ctx.recording.snapshot_capacity=1;
 ctx.recording.snapshot_bytes=987;ctx.recording.texture_frame_indexed=1;ctx.recording.texture_frame_heads[2]=3;
 ctx.recording.texture_frame_tails[2]=3;ctx.recording.texture_frame_hints[2]=3;
 ctx.recording.snapshots[0].pool=H(VkDescriptorPool,20);
 ctx.recording.upload_pages[0]=(PS4GLUploadPage){.buffer=H(VkBuffer,21),.memory=H(VkDeviceMemory,22),.mapped=&ctx,.size=PS4GL_UPLOAD_PAGE_BYTES,.allocation_bytes=PS4GL_UPLOAD_PAGE_BYTES,.used=128};ctx.recording.upload_page_count=1;
 a.snapshots=calloc(1,sizeof(PS4GLSnapshot));a.snapshot_count=a.snapshot_capacity=1;a.snapshot_bytes=123;
 a.snapshots[0].pool=H(VkDescriptorPool,1);
 a.snapshots[0].textures[0]=(PS4GLTextureSnapshot){.sampler=H(VkSampler,2),.image=H(VkImage,3),.view=H(VkImageView,4),.memory=H(VkDeviceMemory,5)};
 a.upload_pages[0]=(PS4GLUploadPage){.buffer=H(VkBuffer,6),.memory=H(VkDeviceMemory,7),.mapped=&a,.size=PS4GL_UPLOAD_PAGE_BYTES,.allocation_bytes=PS4GL_UPLOAD_PAGE_BYTES,.used=512};
 a.upload_pages[1]=(PS4GLUploadPage){.buffer=H(VkBuffer,8),.memory=H(VkDeviceMemory,9),.mapped=&a,.size=64,.allocation_bytes=64,.used=64};a.upload_page_count=2;
 ctx.upload_memory_bytes=2*PS4GL_UPLOAD_PAGE_BYTES+64;
 a.target_pins[0]=ctx.recording.target_pins[0]=1;ctx.target_refs[0]=2;
 a.depth_pins[0]=ctx.recording.depth_pins[0]=1;ctx.depth_refs[0]=2;
 a.attachment_pins[0]=ctx.recording.attachment_pins[0]=1;ctx.attachment_refs[0]=2;
 ctx.targets[0]=(PS4GLRenderTarget){.image=H(VkImage,10),.view=H(VkImageView,11),.width=4,.height=4};
 ctx.depth_stores[0]=(PS4GLDepthStore){.image=H(VkImage,12),.view=H(VkImageView,13),.bytes=64};
 ctx.attachment_targets[0]=(PS4GLAttachmentTarget){.color=1,.depth=1,.framebuffer=H(VkFramebuffer,14)};ctx.target_bytes=128;
 a.query_pins[0]=1;ctx.queries[0]=(PS4GLQuery){.name=1,.pool=H(VkQueryPool,15),.deleted=1,.recorded=1};
 ctx.recording.query_pins[3]=UINT32_C(0x80000000);ctx.queries[127]=(PS4GLQuery){.name=128,.pool=H(VkQueryPool,16),.recorded=1,.pending=1};
 a.texture_cache_pins[0]=ctx.recording.texture_cache_pins[0]=1;ctx.texture_cache_refs[0]=2;
 ctx.texture_cache[0]=(PS4GLTextureSnapshot){.sampler=H(VkSampler,17),.allocation_bytes=64};ctx.texture_cache_bytes=64;
 ctx.gpu_packed_cache=calloc(1,sizeof(*ctx.gpu_packed_cache));ctx.gpu_packed_cache_enabled=1;
 ctx.gpu_packed_cache->entries[0]=(PS4GLGpuPackedEntry){.buffer=H(VkBuffer,18),.memory=H(VkDeviceMemory,19),.allocation=64,.used=2,.invalid=1};ctx.gpu_packed_bytes=64;
 a.gpu_packed_pins[0]=ctx.recording.gpu_packed_pins[0]=1;
 before=ctx.recording;
 ps4glRetireRecordingResources(&ctx,&a);
 assert(!memcmp(&before,&ctx.recording,sizeof(before))&&ctx.command&&ctx.detached_recordings==1);
 assert(ctx.upload_sample_count==7&&ctx.upload_sample_frame_bytes==91&&!strcmp(ctx.allocation_failure,"active B"));
 assert(ctx.texture_snapshot_uploads==17&&ctx.texture_snapshot_reuses==23);
 assert(!a.snapshots&&!a.snapshot_count&&!a.snapshot_bytes&&cpu_frees==1);
 assert(a.upload_page_count==1&&!a.upload_pages[0].used&&ctx.upload_memory_bytes==2*PS4GL_UPLOAD_PAGE_BYTES);
 for(unsigned i=1;i<=5;++i)assert(destroyed[i]==1);
 assert(destroyed[8]==1&&destroyed[9]==1&&destroyed[15]==1);
 for(unsigned i=10;i<=14;++i)assert(!destroyed[i]);assert(!destroyed[16]&&!destroyed[20]&&!destroyed[21]&&!destroyed[22]);
 assert(ctx.target_refs[0]==1&&ctx.depth_refs[0]==1&&ctx.attachment_refs[0]==1&&ctx.target_bytes==128);
 assert(ctx.texture_cache_refs[0]==1&&ctx.gpu_packed_cache->entries[0].used==1&&!destroyed[17]&&!destroyed[18]&&!destroyed[19]);
 assert(ctx.queries[127].recorded&&ctx.queries[127].pending&&!ctx.queries[0].pool);
 ps4glRetireRecordingResources(&ctx,&ctx.recording);assert(ctx.error==GL_INVALID_OPERATION&&!memcmp(&before,&ctx.recording,sizeof(before)));ctx.error=0;
 ctx.upload_pages_transient=1;ps4glRetireRecordingResources(&ctx,&a);assert(!a.upload_page_count&&destroyed[6]==1&&destroyed[7]==1);
 ctx.command=VK_NULL_HANDLE;ctx.detached_recordings=0;ps4glReleaseVertexSnapshots(&ctx);
 assert(cpu_frees==2&&!ctx.upload_memory_bytes&&!ctx.target_bytes&&!ctx.recording.snapshot_count);
 assert(!ctx.upload_sample_count&&!ctx.upload_sample_frame_bytes&&!ctx.allocation_failure&&!ctx.texture_snapshot_uploads&&!ctx.texture_snapshot_reuses);
 for(unsigned i=10;i<=14;++i)assert(destroyed[i]==1);
 assert(destroyed[20]==1&&destroyed[21]==1&&destroyed[22]==1&&!destroyed[16]);
 assert(!ctx.texture_cache_bytes&&!ctx.gpu_packed_bytes&&destroyed[17]==1&&destroyed[18]==1&&destroyed[19]==1);free(ctx.gpu_packed_cache);
 ctx=(PS4GLContext){.snapshot_pool_enabled=1,.command=H(VkCommandBuffer,1),.detached_recordings=1};
 a=(PS4GLRecordingResources){.snapshots=calloc(64,sizeof(PS4GLSnapshot)),.snapshot_count=1,.snapshot_capacity=64};
 a.snapshots[0].pool=H(VkDescriptorPool,23);PS4GLSnapshot *completed=a.snapshots;
 ctx.recording=(PS4GLRecordingResources){.snapshots=calloc(64,sizeof(PS4GLSnapshot)),.snapshot_count=1,.snapshot_capacity=64};
 PS4GLSnapshot *active=ctx.recording.snapshots;before=ctx.recording;unsigned freed_before=cpu_frees;
 ps4glRetireRecordingResources(&ctx,&a);
 assert(!a.snapshots&&ctx.snapshot_pool[0]==completed&&!completed[0].pool&&destroyed[23]==1);
 assert(cpu_frees==freed_before&&!memcmp(&before,&ctx.recording,sizeof(before)));
 ps4glTakeSnapshotPool(&ctx);assert(ctx.recording.snapshots==active&&ctx.snapshot_pool[0]==completed);
 ctx.command=VK_NULL_HANDLE;ctx.detached_recordings=0;ps4glRetireRecordingResources(&ctx,&ctx.recording);
 assert(ctx.snapshot_pool[1]==active);ps4glTakeSnapshotPool(&ctx);
 assert(ctx.recording.snapshots==completed&&ctx.recording.snapshots!=ctx.snapshot_pool[1]&&ctx.snapshot_record_reuses==1);
 ps4glClearSnapshotPool(&ctx);assert(cpu_frees==freed_before+1&&ctx.recording.snapshots==completed);
 ctx.recording.snapshot_count=1;ctx.recording.snapshots[0].pool=H(VkDescriptorPool,24);
 ps4glRetireRecordingResources(&ctx,&ctx.recording);assert(ctx.snapshot_pool[0]==completed&&destroyed[24]==1&&!completed[0].pool);
 ctx.snapshot_pool_enabled=0;ps4glTakeSnapshotPool(&ctx);assert(cpu_frees==freed_before+2&&!ctx.snapshot_pool[0]);
 ctx.snapshot_pool_enabled=1;
 a=(PS4GLRecordingResources){.snapshots=calloc(2048,sizeof(PS4GLSnapshot)),.snapshot_capacity=2048};
 ps4glRetireRecordingResources(&ctx,&a);assert(cpu_frees==freed_before+3&&!a.snapshots&&!ctx.snapshot_pool[0]);
 for(unsigned i=0;i<3;++i){a=(PS4GLRecordingResources){.snapshots=calloc(64,sizeof(PS4GLSnapshot)),.snapshot_capacity=64};ps4glRetireRecordingResources(&ctx,&a);}
 assert(cpu_frees==freed_before+4&&ctx.snapshot_pool[0]&&ctx.snapshot_pool[1]);
 ps4glClearSnapshotPool(&ctx);assert(cpu_frees==freed_before+6);
 puts("PASS completed snapshot pool: active-owner isolation, cleared descriptors, bounded capacity/two slots, disable and teardown");
 puts("PASS explicit retirement: real descriptors, textures, pages, targets and queries retire A while active B and its counters stay intact");
 return 0;
}
