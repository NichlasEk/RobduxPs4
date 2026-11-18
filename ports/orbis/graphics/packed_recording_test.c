/* Actual cache bind/invalidation/retirement paths; Vulkan storage is simulated. */
#undef NDEBUG
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "ps4gl/ps4gl.h"
#include "ps4gl/ps4gl-recording.h"
#include "ps4gl/ps4gl-packed-vulkan.h"
#define H(type,n) ((type)(uintptr_t)(n))
static unsigned creates,destroys,frees,binds,maps;
static VkDeviceSize allocation_size=64;
static VkBuffer last_bound;
static uint64_t next_buffer=10;
VKAPI_ATTR VkResult VKAPI_CALL vkCreateBuffer(VkDevice d,const VkBufferCreateInfo *i,const VkAllocationCallbacks *a,VkBuffer *b){
  (void)d;(void)a;assert(i->size>0 && i->size<=32);*b=H(VkBuffer,++next_buffer);++creates;return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyBuffer(VkDevice d,VkBuffer b,const VkAllocationCallbacks *a){(void)d;(void)a;assert(b);++destroys;}
VKAPI_ATTR void VKAPI_CALL vkGetBufferMemoryRequirements(VkDevice d,VkBuffer b,VkMemoryRequirements *r){(void)d;(void)b;*r=(VkMemoryRequirements){.size=allocation_size,.alignment=16,.memoryTypeBits=1};}
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice p,VkPhysicalDeviceMemoryProperties *r){
  (void)p;memset(r,0,sizeof(*r));r->memoryTypeCount=1;r->memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
}
VKAPI_ATTR VkResult VKAPI_CALL vkAllocateMemory(VkDevice d,const VkMemoryAllocateInfo *i,const VkAllocationCallbacks *a,VkDeviceMemory *m){
  (void)d;(void)i;(void)a;/* Only the 16-byte test payload is backed physically. */
  *m=(VkDeviceMemory)(uintptr_t)calloc(1,64);assert(*m);return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vkFreeMemory(VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks *a){(void)d;(void)a;assert(m);free((void*)(uintptr_t)m);++frees;}
VKAPI_ATTR VkResult VKAPI_CALL vkBindBufferMemory(VkDevice d,VkBuffer b,VkDeviceMemory m,VkDeviceSize offset){(void)d;(void)b;(void)m;assert(!offset);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkMapMemory(VkDevice d,VkDeviceMemory m,VkDeviceSize o,VkDeviceSize size,VkMemoryMapFlags f,void **p){
  (void)d;(void)size;(void)f;assert(!o);*p=(void*)(uintptr_t)m;++maps;return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vkUnmapMemory(VkDevice d,VkDeviceMemory m){(void)d;(void)m;}
VKAPI_ATTR void VKAPI_CALL vkCmdBindVertexBuffers(VkCommandBuffer c,uint32_t first,uint32_t count,const VkBuffer *b,const VkDeviceSize *o){
  assert(c&&!first&&count==PS4GL_MAX_ATTRIBS);for(unsigned i=0;i<count;++i)assert(b[i]==b[0]&&!o[i]);last_bound=b[0];++binds;
}
static PS4GLContext ctx;
static PS4GLRecordingResources a,b;
static unsigned char payload[16];
static void setup(void){
  memset(&ctx,0,sizeof(ctx));memset(&a,0,sizeof(a));memset(&b,0,sizeof(b));
  creates=destroys=frees=binds=maps=0;allocation_size=64;
  ctx.command=H(VkCommandBuffer,1);ctx.program_device=H(VkDevice,1);ctx.physical=H(VkPhysicalDevice,1);ctx.gpu_packed_cache_enabled=1;
}
static void cleanup(void){
  complete_packed_vertices(&ctx);complete_packed_recording(&ctx,&a);complete_packed_recording(&ctx,&b);
  retire_packed_vertices(&ctx,1);assert(ctx.gpu_packed_bytes==0);free(ctx.gpu_packed_cache);
}
int main(void){
  for(unsigned reverse=0;reverse<2;++reverse){
    setup();assert(bind_packed_vertices(&ctx,11,payload,sizeof(payload),0));
    VkBuffer shared=last_bound;assert(bind_packed_vertices(&ctx,11,payload,sizeof(payload),0));
    assert(ctx.gpu_packed_cache->entries[0].used==1&&creates==1&&maps==1);
    assert(ps4glMoveRecordingResources(&a,&ctx.recording));
    assert(!ctx.recording.gpu_packed_pins[0]&&a.gpu_packed_pins[0]==1);
    assert(bind_packed_vertices(&ctx,11,payload,sizeof(payload),0)&&last_bound==shared);
    assert(ctx.gpu_packed_cache->entries[0].used==2&&creates==1);
    assert(ps4glMoveRecordingResources(&b,&ctx.recording));
    assert(!ps4glMoveRecordingResources(&b,&a)); /* Pins alone make a destination occupied. */
    discard_packed_vertices(&ctx,11);retire_packed_vertices(&ctx,1);assert(!destroys&&!frees);
    complete_packed_recording(&ctx,reverse?&b:&a);
    assert(ctx.gpu_packed_cache->entries[0].used==1&&!destroys&&!frees);
    complete_packed_recording(&ctx,reverse?&b:&a); /* Idempotent completion cannot release B. */
    assert(ctx.gpu_packed_cache->entries[0].used==1);
    complete_packed_recording(&ctx,reverse?&a:&b);
    assert(destroys==1&&frees==1&&!ctx.gpu_packed_bytes);
    cleanup();
  }
  /* Exercise word boundaries and the last slot through the real bind path. */
  setup();
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)assert(bind_packed_vertices(&ctx,1000+i,payload,sizeof(payload),0));
  assert(ps4glMoveRecordingResources(&a,&ctx.recording));
  unsigned shared_slots[]={31,32,GPU_PACKED_SLOTS-1};
  for(unsigned i=0;i<3;++i)assert(bind_packed_vertices(&ctx,1000+shared_slots[i],payload,sizeof(payload),0));
  assert(ctx.recording.gpu_packed_pins[0]==UINT32_C(0x80000000)&&ctx.recording.gpu_packed_pins[1]==1&&ctx.recording.gpu_packed_pins[15]==UINT32_C(0x80000000));
  assert(ps4glMoveRecordingResources(&b,&ctx.recording));
  for(unsigned i=0;i<GPU_PACKED_SLOTS;++i)discard_packed_vertices(&ctx,1000+i);
  complete_packed_recording(&ctx,&a);assert(frees==GPU_PACKED_SLOTS-3);
  for(unsigned i=0;i<3;++i)assert(ctx.gpu_packed_cache->entries[shared_slots[i]].used==1);
  complete_packed_recording(&ctx,&b);assert(frees==GPU_PACKED_SLOTS&&!ctx.gpu_packed_bytes);cleanup();
  /* Invalidation cannot recycle or evict storage held by either recording. */
  setup();ctx.gpu_packed_recycle=1;allocation_size=GPU_PACKED_BUDGET;
  memset(payload,0x35,sizeof(payload));assert(bind_packed_vertices(&ctx,21,payload,sizeof(payload),0));
  VkBuffer original=last_bound;void *memory=(void*)(uintptr_t)ctx.gpu_packed_cache->entries[0].memory;
  assert(ps4glMoveRecordingResources(&a,&ctx.recording));
  assert(bind_packed_vertices(&ctx,21,payload,sizeof(payload),0));
  assert(ps4glMoveRecordingResources(&b,&ctx.recording));discard_packed_vertices(&ctx,21);
  memset(payload,0x79,sizeof(payload));unsigned before_maps=maps;
  assert(!bind_packed_vertices(&ctx,22,payload,sizeof(payload),0)&&maps==before_maps);
  assert(((unsigned char*)memory)[0]==0x35&&ctx.gpu_packed_cache->entries[0].buffer==original&&!frees);
  complete_packed_recording(&ctx,&a);
  assert(!bind_packed_vertices(&ctx,22,payload,sizeof(payload),0)&&maps==before_maps&&!frees);
  complete_packed_recording(&ctx,&b);
  assert(bind_packed_vertices(&ctx,22,payload,sizeof(payload),0)&&last_bound==original&&maps==before_maps+1);
  assert(((unsigned char*)memory)[0]==0x79&&ctx.gpu_packed_reuses==1);
  /* Disabling the cache retires completed owners, while another remains pinned. */
  assert(ps4glMoveRecordingResources(&a,&ctx.recording));ctx.gpu_packed_cache_enabled=0;
  complete_packed_vertices(&ctx);assert(!frees);
  complete_packed_recording(&ctx,&a);assert(frees==1&&!ctx.gpu_packed_bytes);
  cleanup();
  setup();ctx.gpu_packed_recycle=1;ctx.gpu_packed_fit=1;
  unsigned char vertices[32]={0};
  assert(bind_packed_vertices(&ctx,31,vertices,32,0));VkBuffer large=last_bound;
  discard_packed_vertices(&ctx,31);
  assert(bind_packed_vertices(&ctx,32,vertices,24,0)&&last_bound!=large);
  VkBuffer medium=last_bound;discard_packed_vertices(&ctx,32);complete_packed_vertices(&ctx);
  memset(vertices,0x74,sizeof(vertices));
  assert(bind_packed_vertices(&ctx,33,vertices,16,4)&&last_bound==medium&&creates==2);
  unsigned char *backing=(unsigned char*)(uintptr_t)ctx.gpu_packed_cache->entries[1].memory;
  assert(backing[3]==0 && backing[4]==0x74 && backing[15]==0x74);
  assert(ctx.gpu_packed_skipped_bytes==4);
  assert(ctx.gpu_packed_fit_reuses==1&&ctx.gpu_packed_bytes==128);
  assert(bind_packed_vertices(&ctx,33,vertices,16,4)&&ctx.gpu_packed_hits==1);
  discard_packed_vertices(&ctx,33);complete_packed_vertices(&ctx);
  assert(bind_packed_vertices(&ctx,34,vertices,24,0)&&last_bound==medium);
  assert(!memcmp((void*)(uintptr_t)ctx.gpu_packed_cache->entries[1].memory,vertices,24));
  cleanup();
  puts("PASS packed recording pins: deduplication, transfer, completion order, invalidation, budget, recycle and disable");
  return 0;
}
