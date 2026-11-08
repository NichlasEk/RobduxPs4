/* Exercise production creation/collection with deterministic Vulkan failures.
 * Native fixtures separately check pixels and real command submission. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ps4gl/ps4gl-target-recording.h"
#include "ps4gl/ps4gl-recording.h"
#define H(t,n) ((t)(uintptr_t)(n))
static PS4GLContext ctx;
static PS4GLRecordingResources a,b;
static PS4GLSnapshot upload;
static unsigned handles,barriers,copies,images,views,frames;
static int fail_frame,fail_upload;
static int upload_vertices(PS4GLContext* c,const void* p,size_t n,size_t v,GLenum i){
 (void)p;(void)n;(void)v;(void)i;if(fail_upload)return 0;
 upload.buffer=H(VkBuffer,999);c->recording.snapshots=&upload;c->recording.snapshot_count=1;return 1;
}
#include "ps4gl/ps4gl-framebuffer-vulkan.h"
/* Every recorded image must already be in a stable pinned slot. */
static void check_image(VkImage image){
 for(unsigned i=0;i<PS4GL_MAX_TARGETS;++i)if(ctx.targets[i].image==image||ctx.targets[i].depth_image==image){assert(ctx.target_refs[i]);return;}
 for(unsigned i=0;i<PS4GL_MAX_DEPTH_STORES;++i)if(ctx.depth_stores[i].image==image){assert(ctx.depth_refs[i]);return;}
 assert(!"unowned recorded image");
}
VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier(VkCommandBuffer c,VkPipelineStageFlags s,VkPipelineStageFlags d,VkDependencyFlags f,uint32_t n,const VkMemoryBarrier* m,uint32_t bn,const VkBufferMemoryBarrier* bm,uint32_t in,const VkImageMemoryBarrier* im){
 (void)c;(void)s;(void)d;(void)f;(void)n;(void)m;(void)bn;(void)bm;for(unsigned i=0;i<in;++i)check_image(im[i].image);++barriers;
}
VKAPI_ATTR void VKAPI_CALL vkCmdCopyBufferToImage(VkCommandBuffer c,VkBuffer b,VkImage i,VkImageLayout l,uint32_t n,const VkBufferImageCopy* p){(void)c;(void)b;(void)l;(void)n;(void)p;check_image(i);++copies;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateImage(VkDevice d,const VkImageCreateInfo* p,const VkAllocationCallbacks* a,VkImage* o){(void)d;(void)p;(void)a;*o=H(VkImage,++handles);return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkGetImageMemoryRequirements(VkDevice d,VkImage i,VkMemoryRequirements* r){(void)d;(void)i;*r=(VkMemoryRequirements){.size=64,.alignment=16,.memoryTypeBits=1};}
VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice d,VkPhysicalDeviceMemoryProperties* p){(void)d;*p=(VkPhysicalDeviceMemoryProperties){.memoryTypeCount=1};p->memoryTypes[0].propertyFlags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;}
VKAPI_ATTR VkResult VKAPI_CALL vkAllocateMemory(VkDevice d,const VkMemoryAllocateInfo* p,const VkAllocationCallbacks* a,VkDeviceMemory* o){(void)d;(void)p;(void)a;*o=H(VkDeviceMemory,++handles);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkBindImageMemory(VkDevice d,VkImage i,VkDeviceMemory m,VkDeviceSize s){(void)d;(void)i;(void)m;(void)s;return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateImageView(VkDevice d,const VkImageViewCreateInfo* p,const VkAllocationCallbacks* a,VkImageView* o){(void)d;(void)p;(void)a;*o=H(VkImageView,++handles);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateRenderPass(VkDevice d,const VkRenderPassCreateInfo* p,const VkAllocationCallbacks* a,VkRenderPass* o){(void)d;(void)p;(void)a;*o=H(VkRenderPass,++handles);return VK_SUCCESS;}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateFramebuffer(VkDevice d,const VkFramebufferCreateInfo* p,const VkAllocationCallbacks* a,VkFramebuffer* o){(void)d;(void)p;(void)a;if(fail_frame)return VK_ERROR_OUT_OF_DEVICE_MEMORY;*o=H(VkFramebuffer,++handles);return VK_SUCCESS;}
VKAPI_ATTR void VKAPI_CALL vkDestroyFramebuffer(VkDevice d,VkFramebuffer f,const VkAllocationCallbacks* a){(void)d;(void)f;(void)a;++frames;}
VKAPI_ATTR void VKAPI_CALL vkDestroyImageView(VkDevice d,VkImageView v,const VkAllocationCallbacks* a){
 (void)d;(void)a;
 /* All dependent pair framebuffers must be gone before their views. */
 for(unsigned i=0;i<PS4GL_MAX_ATTACHMENT_TARGETS;++i){PS4GLAttachmentTarget* t=&ctx.attachment_targets[i];
  if(t->framebuffer)assert(ctx.targets[t->color-1].view!=v&&ctx.depth_stores[t->depth-1].view!=v);
 }++views;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyImage(VkDevice d,VkImage i,const VkAllocationCallbacks* a){(void)d;(void)i;(void)a;++images;}
VKAPI_ATTR void VKAPI_CALL vkFreeMemory(VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks* a){(void)d;(void)m;(void)a;}
static void setup(void){
 memset(&ctx,0,sizeof(ctx));memset(&a,0,sizeof(a));memset(&b,0,sizeof(b));handles=barriers=copies=images=views=frames=0;fail_frame=fail_upload=0;
 ctx.textures[0]=(PS4GLTexture){.width=4,.height=4,.internal_format=GL_RGBA};
 ctx.renderbuffers[0].storage.width=ctx.renderbuffers[0].storage.height=4;
}
int main(void){
 for(unsigned reverse=0;reverse<2;++reverse){
  setup();assert(create_target(&ctx,&ctx.textures[0]));assert(create_depth_store(&ctx,&ctx.renderbuffers[0]));
  VkFramebuffer fb=attachment_framebuffer(&ctx,1,1);assert(fb&&attachment_framebuffer(&ctx,1,1)==fb);
  assert(ctx.target_refs[0]==1&&ctx.depth_refs[0]==1&&ctx.attachment_refs[0]==1);
  assert(ps4glMoveRecordingResources(&a,&ctx.recording));assert(attachment_framebuffer(&ctx,1,1)==fb);
  assert(ctx.target_refs[0]==2&&ctx.depth_refs[0]==2&&ctx.attachment_refs[0]==2);
  assert(ps4glMoveRecordingResources(&b,&ctx.recording));
  /* GL storage replacement removes the names, not in-flight generations. */
  ctx.textures[0].render_target=ctx.renderbuffers[0].depth_storage=0;
  collect_targets(&ctx,0);assert(!images&&!frames&&ctx.target_bytes==128);
  complete_target_recording(&ctx,reverse?&b:&a);complete_target_recording(&ctx,reverse?&b:&a);
  collect_targets(&ctx,1);assert(!images&&!frames&&ctx.target_bytes==128);
  complete_target_recording(&ctx,reverse?&a:&b);collect_targets(&ctx,0);
  assert(images==2&&views==2&&frames==2&&!ctx.target_bytes);
 }
 setup();assert(create_target(&ctx,&ctx.textures[0]));assert(create_depth_store(&ctx,&ctx.renderbuffers[0]));
 fail_frame=1;assert(!attachment_framebuffer(&ctx,1,1));assert(barriers==2);
 collect_targets(&ctx,1);assert(!images&&!frames&&ctx.target_bytes==128);
 complete_target_recording(&ctx,&ctx.recording);collect_targets(&ctx,1);assert(images==2&&!ctx.target_bytes);
 for(unsigned fail=0;fail<2;++fail){
  setup();ctx.textures[0].owned_depth_stencil=1;ctx.textures[0].cpu_contents_defined=1;fail_upload=fail;
  assert(create_target(&ctx,&ctx.textures[0])==!fail);
  if(fail){assert(!barriers&&!copies&&!ctx.target_refs[0]&&!ctx.target_bytes&&!ctx.textures[0].render_target);}
  else {assert(barriers==3&&copies==1&&ctx.target_refs[0]==1&&ctx.target_bytes==128);
   collect_targets(&ctx,1);assert(!images);complete_target_recording(&ctx,&ctx.recording);collect_targets(&ctx,1);}
  assert(images==2&&views==2&&frames==1&&!ctx.target_bytes);
 }
 /* Cross-word limits and pin-only destinations cannot lose ownership. */
 setup();unsigned slots[]={31,32,63,127};
 for(unsigned j=0;j<4;++j){unsigned i=slots[j];pin_render_target(&ctx,i+1);pin_render_target(&ctx,i+1);assert(ctx.target_refs[i]==1);}
 pin_depth_store(&ctx,64);ctx.attachment_targets[63].color=128;ctx.attachment_targets[63].depth=64;pin_attachment_target(&ctx,63);
 assert(ctx.depth_refs[63]==1&&ctx.target_refs[127]==1&&ctx.attachment_refs[63]==1);
 assert(ps4glMoveRecordingResources(&a,&ctx.recording));
 b.target_pins[3]=1;assert(!ps4glMoveRecordingResources(&b,&a));b.target_pins[3]=0;
 b.depth_pins[1]=1;assert(!ps4glMoveRecordingResources(&b,&a));b.depth_pins[1]=0;
 b.attachment_pins[1]=1;assert(!ps4glMoveRecordingResources(&b,&a));b.attachment_pins[1]=0;
 assert(ps4glMoveRecordingResources(&b,&a));complete_target_recording(&ctx,&b);
 for(unsigned j=0;j<4;++j)assert(!ctx.target_refs[slots[j]]);assert(!ctx.depth_refs[63]&&!ctx.attachment_refs[63]);
 puts("PASS target recording: shared owners, collection order, replaced storage, failed framebuffer/upload, pre-command pins and boundaries");
 return 0;
}
